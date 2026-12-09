//
// Created by Monika on 08.08.2026.
//

#include <Utils/Flux/Runtime/FluxRuntime.h>
#include <Utils/Flux/Runtime/FluxUtils.h>
#include <Utils/Flux/Graph/FluxCompileUtils.h>
#include <Utils/Reflection/TypeInfoSerialization.h>
#include <Utils/Reflection/Method.h>
#include <Utils/Reflection/Property.h>
#include <Utils/TypeTraits/SRClassMeta.h>
#include <Utils/Serialization/JsonSerialization.h>

#include <Enum/UpdateMode.hpp>

namespace SR_FLUX_NS {
    /// thread_local не экспортируется из DLL, поэтому доступ только через FluxRuntime::GetCurrent
    static thread_local FluxRuntime* g_pCurrentFluxRuntime = nullptr;

    FluxRuntime::FluxRuntime() { }

    FluxRuntime::FluxRuntime(const FluxProgram* pProgram)
        : m_program(pProgram)
    {
        m_maxRegisters = m_program->requiredRegisters;
    }

    FluxRuntime::~FluxRuntime() {
        m_constants.clear();
        m_storage.clear();
        m_executions.clear();
        m_pendingExecutions.clear();
        m_callArguments.clear();
        for (auto&& pPool : m_callResultPools) {
            if (pPool) {
                pPool->ReleaseOwner();
            }
        }
    }

    FluxRuntime* FluxRuntime::GetCurrent() noexcept {
        return g_pCurrentFluxRuntime;
    }

    void FluxRuntime::Emit(StringView labelName, const Vector<Reflection::Value>& args, UpdateMode updateMode, bool ignoreExisting) {
        SR_TRACY_ZONE;
        if (m_hasErrors) {
            return;
        }
        SR_MAYBE_UNUSED const bool isCreated = CreateExecution(labelName, args, updateMode, ignoreExisting);
    }

    bool FluxRuntime::RunToCompletion(StringView labelName, const Vector<Reflection::Value>& args) {
        SR_TRACY_ZONE;

        if (m_isExecuting) {
            SR_ERROR("FluxRuntime::RunToCompletion() : event \"{}\" is run from the execution of the same runtime!", labelName);
            return false;
        }

        if (m_hasErrors || !Initialize()) {
            m_hasErrors = true;
            return false;
        }

        const SizeType firstExecution = m_executions.size();
        if (!CreateExecution(labelName, args, UpdateMode::Any, false)) {
            return false;
        }

        FluxRuntime* pPrevious = g_pCurrentFluxRuntime;
        g_pCurrentFluxRuntime = this;
        m_isExecuting = true;

        uint32_t budget = m_maxRunInstructions;
        bool isSuccess = true;

        /// исполнения, порождённые fork, добавляются в конец списка и доходят до завершения в этом же цикле
        for (SizeType i = firstExecution; i < m_executions.size(); ++i) {
            while (budget > 0 && m_executions[i].CanBeExecuted()) {
                const uint32_t used = Execute(m_executions[i], budget);
                budget -= used;
                if (m_executions[i].instructionPointer >= m_program->instructions.size()) {
                    m_executions[i].state = FluxExecutionState::Finished;
                }
                else if (used == 0 && m_executions[i].CanBeExecuted()) {
                    SR_ERROR("FluxRuntime::RunToCompletion() : execution of event \"{}\" is stuck!", labelName);
                    m_executions[i].state = FluxExecutionState::Error;
                }
                FlushPendingExecutions();
            }

            if (m_executions[i].state == FluxExecutionState::Error) {
                isSuccess = false;
                if (!m_continueOnError) {
                    break;
                }
            }

            if (budget == 0) {
                SR_ERROR("FluxRuntime::RunToCompletion() : event \"{}\" exceeded {} instructions!", labelName, m_maxRunInstructions);
                isSuccess = false;
                break;
            }
        }

        m_isExecuting = false;
        g_pCurrentFluxRuntime = pPrevious;

        FlushPendingExecutions();

        for (SizeType i = firstExecution; i < m_executions.size(); ++i) {
            m_poolExecutions.emplace_back(std::move(m_executions[i]));
        }
        m_executions.resize(firstExecution);

        if (!isSuccess && !m_continueOnError) {
            m_hasErrors = true;
        }

        return isSuccess;
    }

    bool FluxRuntime::CreateExecution(StringView labelName, const Vector<Reflection::Value>& args, UpdateMode updateMode, bool ignoreExisting) {
        auto&& pIt = std::find_if(m_program->labels.begin(), m_program->labels.end(), [&](const FluxLabel& label) {
            return label.name == labelName;
        });
        if (pIt == m_program->labels.end()) {
            if (!ignoreExisting) {
                SR_ERROR("FluxRuntime::CreateExecution() : label \"{}\" not found!", labelName);
            }
            return false;
        }
        if (m_executions.size() + m_pendingExecutions.size() >= m_maxExecutions) {
            SR_ERROR("FluxRuntime::CreateExecution() : max executions {} reached!", m_maxExecutions);
            return false;
        }

        /// во время исполнения список исполнений менять нельзя: новое добавится между шагами планировщика
        auto&& executions = m_isExecuting ? m_pendingExecutions : m_executions;

        if (m_poolExecutions.empty()) {
            executions.emplace_back();
        }
        else {
            executions.emplace_back(std::move(m_poolExecutions.back()));
            m_poolExecutions.pop_back();
        }

        auto&& execution = executions.back();
        execution.valueStack.clear();
        execution.callStack.clear();
        for (uint32_t i = 0; i < execution.frameDepth; ++i) {
            execution.frames[i].clear();
        }
        execution.frameDepth = 0;
        execution.state = FluxExecutionState::None;

        execution.instructionPointer = pIt->instructionPointer;
        execution.registers.resize(m_maxRegisters);
        execution.emittedLabel = pIt->name;
        execution.updateMode = updateMode;
        for (auto&& arg : args) {
            execution.valueStack.emplace_back(arg);
        }

        return true;
    }

    void FluxRuntime::Update(float_t dt, UpdateMode updateMode) {
        SR_TRACY_ZONE;

        if (m_isExecuting) {
            SR_ERROR("FluxRuntime::Update() : runtime is updated from its own execution!");
            return;
        }

        if (m_hasErrors || !Initialize()) {
            m_hasErrors = true;
            return;
        }

        Accumulator& accumulator = updateMode == UpdateMode::FixedUpdate ? m_fixedAccumulator : m_accumulator;

        if (m_executions.empty()) {
            accumulator.time = 0.f;
            return;
        }

        accumulator.time += dt;

        const float_t floatingTicks = accumulator.time / m_tickDuration;
        const auto ticks = static_cast<uint32_t>(floatingTicks);
        int64_t budget = m_budgetPerTick * ticks;
        accumulator.time -= static_cast<float_t>(ticks) * m_tickDuration;

        uint32_t executionIndex = m_executions.size();
        bool hasAvailable = true;

        if (budget <= 0) {
            accumulator.input.Accumulate();
            return;
        }

        accumulator.input.Apply(1);

        FluxRuntime* pPrevious = g_pCurrentFluxRuntime;
        g_pCurrentFluxRuntime = this;
        m_isExecuting = true;

        while (budget > 0) {
            const auto budgetPerExecution = SR_MAX(1, m_executions.size() / budget);

            if (++executionIndex >= m_executions.size()) {
                executionIndex = 0;
                if (!hasAvailable) {
                    break;
                }
                hasAvailable = false;
            }

            FluxExecution& execution = m_executions[executionIndex];
            const bool updateModeSuitable = execution.updateMode == UpdateMode::Any || execution.updateMode == updateMode;
            if (!updateModeSuitable || !execution.CanBeExecuted()) {
                continue;
            }
            hasAvailable = true;

            budget -= Execute(execution, budgetPerExecution);

            const bool hasError = execution.state == FluxExecutionState::Error;

            /// ссылка на исполнение после этого недействительна - список мог перевыделиться
            FlushPendingExecutions();

            if (hasError && !m_continueOnError) {
                m_hasErrors = true;
                break;
            }
        }

        m_isExecuting = false;
        g_pCurrentFluxRuntime = pPrevious;

        accumulator.input.Reset();

        FlushPendingExecutions();

        for (auto&& pIt = m_executions.begin(); pIt != m_executions.end(); ) {
            if (auto&& execution = *pIt; execution.IsFinished()) {
                m_poolExecutions.emplace_back(std::move(execution));
                pIt = m_executions.erase(pIt);
            }
            else {
                ++pIt;
            }
        }
    }

    uint32_t FluxRuntime::Execute(FluxExecution& execution, uint32_t budget) {
        const FluxProgram& program = *m_program;
        auto&& instructions = program.instructions;

        uint32_t usedBudget = 0;

        for (; usedBudget < budget && execution.instructionPointer < instructions.size(); ++usedBudget) {
            const FluxInstruction& instruction = instructions[execution.instructionPointer];
            if (!ExecuteInstruction(execution, instruction)) {
                break;
            }
            ++execution.instructionPointer;
        }

        return usedBudget;
    }

    bool FluxRuntime::ExecuteInstruction(FluxExecution& execution, const FluxInstruction& instruction) {
        SR_TRACY_ZONE;

        if (m_validation && !ValidateInstruction(execution, instruction)) SR_UNLIKELY_ATTRIBUTE {
            return false;
        }

        auto&& pOperands = instruction.operands.data();

        switch (instruction.opcode) {
            case FluxOpcode::Copy: {
                auto&& srcType = GetRegisterType(execution, pOperands[0]);
                auto&& dstType = GetRegisterType(execution, pOperands[1]);
                auto&& src = GetRegister(execution, pOperands[0], srcType, RegisterOperation::Read);
                auto&& dst = GetRegister(execution, pOperands[1], dstType, RegisterOperation::Write);
                dst = src.Copy();
                break;
            }
            case FluxOpcode::Move: {
                auto&& srcType = GetRegisterType(execution, pOperands[0]);
                auto&& dstType = GetRegisterType(execution, pOperands[1]);
                auto&& src = GetRegister(execution, pOperands[0], srcType, RegisterOperation::Write);
                auto&& dst = GetRegister(execution, pOperands[1], dstType, RegisterOperation::Write);
                dst = std::move(src);
                break;
            }
            case FluxOpcode::Swap: {
                auto&& srcType = GetRegisterType(execution, pOperands[0]);
                auto&& dstType = GetRegisterType(execution, pOperands[1]);
                auto&& src = GetRegister(execution, pOperands[0], srcType, RegisterOperation::Write);
                auto&& dst = GetRegister(execution, pOperands[1], dstType, RegisterOperation::Write);
                std::swap(src, dst);
                break;
            }
            case FluxOpcode::Ref: {
                auto&& srcType = GetRegisterType(execution, pOperands[0]);
                auto&& dstType = GetRegisterType(execution, pOperands[1]);
                auto&& src = GetRegister(execution, pOperands[0], srcType, RegisterOperation::Read);
                auto&& dst = GetRegister(execution, pOperands[1], dstType, RegisterOperation::Write);
                dst = src.Ref();
                break;
            }
            case FluxOpcode::Cast: {
                if (m_validation && instruction.callable.object.empty()) SR_UNLIKELY_ATTRIBUTE {
                    SR_ERROR("FluxRuntime::ExecuteInstruction() : cast target type is not specified!");
                    execution.state = FluxExecutionState::Error;
                    return false;
                }
                auto&& srcType = GetRegisterType(execution, pOperands[0]);
                auto&& dstType = GetRegisterType(execution, pOperands[1]);
                auto&& src = GetRegister(execution, pOperands[0], srcType, RegisterOperation::Read);
                auto&& dst = GetRegister(execution, pOperands[1], dstType, RegisterOperation::Write);
                Reflection::Value casted = FluxUtils::Instance().Cast(src, instruction.callable.object);
                /// признак успеха читается инструкцией br из нулевого регистра
                Reflection::Value isSuccessful = Reflection::Value::Create<bool>(casted.IsValid());
                dst = std::move(casted);
                GetResultRegister(execution) = std::move(isSuccessful);
                break;
            }
            case FluxOpcode::Property:
                if (!GetProperty(execution, instruction)) SR_UNLIKELY_ATTRIBUTE {
                    return false;
                }
                break;
            case FluxOpcode::SetProperty:
                if (!SetProperty(execution, instruction)) SR_UNLIKELY_ATTRIBUTE {
                    return false;
                }
                break;
            case FluxOpcode::Return: {
                if (execution.callStack.empty()) {
                    execution.state = FluxExecutionState::Finished;
                    return false;
                }
                execution.instructionPointer = execution.callStack.back() - 1; // -1 because we will increment it after this instruction
                execution.callStack.pop_back();
                if (execution.frameDepth > 0) {
                    --execution.frameDepth;
                    std::swap(execution.registers, execution.frames[execution.frameDepth]);
                    /// регистры вызванной функции держат объекты и слоты пулов результатов
                    execution.frames[execution.frameDepth].clear();
                }
                break;
            }
            case FluxOpcode::CallLabel: {
                if (execution.callStack.size() >= m_maxCallDepth) SR_UNLIKELY_ATTRIBUTE {
                    SR_ERROR("FluxRuntime::ExecuteInstruction() : call depth {} exceeded!", m_maxCallDepth);
                    execution.state = FluxExecutionState::Error;
                    return false;
                }
                if (execution.frames.size() <= execution.frameDepth) {
                    execution.frames.emplace_back();
                }
                auto&& frame = execution.frames[execution.frameDepth];
                std::swap(execution.registers, frame);
                ++execution.frameDepth;
                execution.registers.clear();
                execution.registers.resize(m_maxRegisters);

                execution.callStack.emplace_back(execution.instructionPointer + 1);
                execution.instructionPointer = m_program->labels[pOperands[0]].instructionPointer - 1;
                break;
            }
            case FluxOpcode::Push: {
                auto&& srcType = GetRegisterType(execution, instruction.operands[0]);
                auto&& src = GetRegister(execution, instruction.operands[0], srcType, RegisterOperation::Read);
                execution.valueStack.emplace_back(src.Copy());
                break;
            }
            case FluxOpcode::Pop: {
                if (m_validation && execution.valueStack.empty()) SR_UNLIKELY_ATTRIBUTE {
                    SR_ERROR("FluxRuntime::ExecuteInstruction() : value stack is empty!");
                    execution.state = FluxExecutionState::Error;
                    return false;
                }
                auto&& dstType = GetRegisterType(execution, pOperands[0]);
                auto&& dst = GetRegister(execution, pOperands[0], dstType, RegisterOperation::Write);
                dst = std::move(execution.valueStack.back());
                execution.valueStack.pop_back();
                break;
            }
            case FluxOpcode::Jump: {
                auto&& labelId = pOperands[0];
                execution.instructionPointer = m_program->labels[labelId].instructionPointer - 1;
                break;
            }
            case FluxOpcode::Branch: {
                auto&& labelId = pOperands[0];
                auto&& conditionValue = GetResultRegister(execution);
                auto&& type = conditionValue.GetTypeInfo();
                if (m_validation) SR_UNLIKELY_ATTRIBUTE {
                    if (type.kind != Reflection::TypeKind::Bool) {
                        SR_ERROR("FluxRuntime::ExecuteInstruction() : branch condition must be a boolean type!");
                        if (!m_continueOnError) {
                            execution.state = FluxExecutionState::Error;
                            return false;
                        }
                        return true;
                    }
                }
                const bool condition = *conditionValue.Cast<bool>();
                if (condition) {
                    execution.instructionPointer = m_program->labels[labelId].instructionPointer - 1;
                }
                break;
            }
            case FluxOpcode::Call:
                if (!CallMethod(execution, instruction)) SR_UNLIKELY_ATTRIBUTE {
                    return false;
                }
                break;
            case FluxOpcode::Fork:
                if (!ForkExecution(execution, instruction)) SR_UNLIKELY_ATTRIBUTE {
                    return false;
                }
                break;
            default:
                SR_ERROR("FluxRuntime::ExecuteInstruction() : unhandled opcode!");
                execution.state = FluxExecutionState::Error;
                return false;
        }

        if (m_onInstructionExecutedCallback) {
            m_onInstructionExecutedCallback(execution, instruction);
        }

        return true;
    }

    bool FluxRuntime::ValidateInstruction(FluxExecution& execution, const FluxInstruction& instruction) const {
        SR_TRACY_ZONE;

        if (instruction.opcode == FluxOpcode::Unknown) {
            SR_ERROR("FluxRuntime::ValidateInstruction() : unknown opcode!");
            execution.state = FluxExecutionState::Error;
            return false;
        }

        /// Cast и Property, как и бинарные пересылки, принимают источник и приёмник,
        /// SetProperty - объект и значение
        if (instruction.opcode >= FluxOpcode::Copy && instruction.opcode <= FluxOpcode::SetProperty) {
            if (instruction.operands.size() != 2) {
                SR_ERROR("FluxRuntime::ValidateInstruction() : invalid number of operands for opcode {}!", static_cast<uint32_t>(instruction.opcode));
                execution.state = FluxExecutionState::Error;
                return false;
            }
        }
        else if (instruction.opcode == FluxOpcode::Jump || instruction.opcode == FluxOpcode::Branch || instruction.opcode == FluxOpcode::CallLabel) {
            if (instruction.operands.size() != 1) {
                SR_ERROR("FluxRuntime::ValidateInstruction() : invalid number of operands for opcode {}!", static_cast<uint32_t>(instruction.opcode));
                execution.state = FluxExecutionState::Error;
                return false;
            }
            auto&& labelId = instruction.operands[0];
            if (labelId >= m_program->labels.size()) {
                SR_ERROR("FluxRuntime::ValidateInstruction() : invalid label id {}!", labelId);
                execution.state = FluxExecutionState::Error;
                return false;
            }
        }
        else if (instruction.opcode == FluxOpcode::Fork) {
            /// все операнды fork являются метками ветвей
            if (instruction.operands.empty()) {
                SR_ERROR("FluxRuntime::ValidateInstruction() : fork has no branches!");
                execution.state = FluxExecutionState::Error;
                return false;
            }
            for (auto&& labelId : instruction.operands) {
                if (labelId >= m_program->labels.size()) {
                    SR_ERROR("FluxRuntime::ValidateInstruction() : invalid label id {}!", labelId);
                    execution.state = FluxExecutionState::Error;
                    return false;
                }
            }
        }
        else if (instruction.opcode >= FluxOpcode::Push && instruction.opcode <= FluxOpcode::Pop || instruction.opcode == FluxOpcode::Branch) {
            if (instruction.operands.size() != 1) {
                SR_ERROR("FluxRuntime::ValidateInstruction() : invalid number of operands for opcode {}!", static_cast<uint32_t>(instruction.opcode));
                execution.state = FluxExecutionState::Error;
                return false;
            }
        }

        if (instruction.opcode != FluxOpcode::Jump && instruction.opcode != FluxOpcode::Branch && instruction.opcode != FluxOpcode::Fork &&
            instruction.opcode != FluxOpcode::CallLabel
        ) {
            for (auto&& operand : instruction.operands) {
                if (GetRegisterType(execution, operand) == RegisterType::Invalid) {
                    return false;
                }
            }
        }

        return true;
    }

    RegisterType FluxRuntime::GetRegisterType(FluxExecution& execution, FluxRegisterId registerId) const {
        const auto constantCount = m_program->constants.size();
        const auto storageCount = m_program->storage.size();

        if (registerId < constantCount) {
            return RegisterType::Constant;
        }
        else if (registerId < constantCount + storageCount) {
            return RegisterType::Storage;
        }
        else if (!m_validation) {
            return RegisterType::Register;
        }
        else if (registerId < constantCount + storageCount + execution.registers.size()) {
            if (registerId >= (m_maxRegisters + constantCount + storageCount)) {
                SR_ERROR("FluxRuntime::GetRegisterType() : register id {} exceeds max registers {}!", registerId, (m_maxRegisters + constantCount + storageCount));
                execution.state = FluxExecutionState::Error;
                return RegisterType::Invalid;
            }
            return RegisterType::Register;
        }

        SR_ERROR("FluxRuntime::GetRegisterType() : invalid register id {}!", registerId);
        execution.state = FluxExecutionState::Error;
        return RegisterType::Invalid;
    }

    Reflection::Value& FluxRuntime::GetRegister(FluxExecution& execution, FluxRegisterId registerId, RegisterType type, RegisterOperation operation) {
        static Reflection::Value dummy;

        switch (type) {
            case RegisterType::Register: {
                const auto index = (registerId - m_constants.size()) - m_storage.size();
                return execution.registers[index];
            }
            case RegisterType::Constant: {
                if (operation == RegisterOperation::Write) {
                    SR_ERROR("FluxRuntime::GetRegister() : cannot write to constant register {}!", registerId);
                    execution.state = FluxExecutionState::Error;
                    return dummy;
                }
                return m_constants[registerId];
            }
            case RegisterType::Storage:
                return m_storage[registerId - m_program->constants.size()];
            default:
                break;
        }

        SR_ERROR("FluxRuntime::GetRegister() : invalid register type!");
        execution.state = FluxExecutionState::Error;
        return dummy;
    }

    bool FluxRuntime::Initialize() {
        if (m_initialized) {
            return true;
        }

        SR_TRACY_ZONE;

        m_constants.clear();
        m_storage.clear();
        m_constants.resize(m_program->constants.size());
        m_storage.resize(m_program->storage.size());
        m_callResultPools.resize(m_program->instructions.size());
        m_callMethods.resize(m_program->instructions.size());
        for (SizeType i = 0; i < m_program->instructions.size(); ++i) {
            auto&& instruction = m_program->instructions[i];
            if (instruction.opcode != FluxOpcode::Call) {
                continue;
            }
            auto&& pMethod = instruction.callable.FindMethodMeta();
            if (!pMethod) {
                SR_ERROR("FluxRuntime::Initialize() : method {} not found!", instruction.callable.function);
                return false;
            }
            m_callMethods[i] = pMethod;
            if (pMethod->HasReturn() && !pMethod->IsReturnsReference() && !m_callResultPools[i]) {
                m_callResultPools[i] = new Reflection::ValuePool(pMethod->GetReturnType(), m_maxRegisters + 1);
            }
        }
        for (auto&& instruction : m_program->instructions) {
            m_callArguments.reserve(instruction.operands.size());
            m_callValues.reserve(instruction.operands.size());
        }

        for (SizeType i = 0; i < m_program->constants.size(); ++i) {
            if (m_constants[i] = LoadFluxVariable(m_program->constants[i]); !m_constants[i].IsValid()) {
                SR_ERROR("FluxRuntime::Initialize() : failed to load constant variable {}!", m_program->constants[i].type);
                return false;
            }
        }

        for (SizeType i = 0; i < m_program->storage.size(); ++i) {
            if (m_storage[i] = LoadFluxVariable(m_program->storage[i]); !m_storage[i].IsValid()) {
                SR_ERROR("FluxRuntime::Initialize() : failed to load storage variable {}!", m_program->storage[i].type);
                return false;
            }
        }

        m_initialized = true;
        return true;
    }

    Reflection::Value& FluxRuntime::GetResultRegister(FluxExecution& execution) {
        if (execution.registers.empty()) {
            SR_ERROR("FluxRuntime::GetResultRegister() : no registers available!");
            execution.state = FluxExecutionState::Error;
            static Reflection::Value dummy;
            return dummy;
        }
        return execution.registers.front();
    }

    bool FluxRuntime::CallMethod(FluxExecution& execution, const FluxInstruction& instruction) {
        SR_TRACY_ZONE;

        m_callArguments.clear();
        m_callValues.clear();

        SRClass* pCallable = GetSingletonCallableInstance(instruction.callable);
        const bool isSingleton = pCallable;

        for (SizeType i = isSingleton ? 0 : 1; i < instruction.operands.size(); ++i) {
            const auto operand = instruction.operands[i];
            auto&& argType = GetRegisterType(execution, operand);
            auto&& pArgValue = GetRegister(execution, operand, argType, RegisterOperation::Read);
            m_callValues.emplace_back(&pArgValue);
        }

        if (!pCallable) {
            if (instruction.operands.empty()) SR_UNLIKELY_ATTRIBUTE {
                SR_ERROR("FluxRuntime::CallMethod() : no callable provided!");
                execution.state = FluxExecutionState::Error;
                return false;
            }

            auto&& callableType = GetRegisterType(execution, instruction.operands[0]);
            Reflection::Value& callable = GetRegister(execution, instruction.operands[0], callableType, RegisterOperation::Read);

            auto&& typeInfo = callable.GetTypeInfo();
            if (typeInfo.kind == Reflection::TypeKind::Object) {
                pCallable = (SRClass*)typeInfo.vtable.pGetTypeController(callable.GetStorage());
            }
            else if (typeInfo.kind == Reflection::TypeKind::SharedPtr) {
                const SR_HTYPES_NS::RefAccessor accessor(typeInfo.vtable.pGetTypeController(callable.GetStorage()), typeInfo.vtable.pRefOps);
                pCallable = accessor.GetSRClass();
                if (!pCallable) {
                    SR_ERROR("FluxRuntime::CallMethod() : failed to get callable type from SharedPtr! Next type: {}", typeInfo.pNext[0]->name);
                    execution.state = FluxExecutionState::Error;
                    return false;
                }
            }

            if (!pCallable) {
                SR_ERROR("FluxRuntime::CallMethod() : failed to get callable type!");
                execution.state = FluxExecutionState::Error;
                return false;
            }
        }

        auto&& pFunction = m_callMethods[execution.instructionPointer];
        if (!pFunction) {
            SR_ERROR("FluxRuntime::CallMethod() : method \"{}\" not found in class \"{}\"!", instruction.callable.function, pCallable->GetMeta()->GetFactoryName());
            execution.state = FluxExecutionState::Error;
            return false;
        }

        const bool hasReturn = pFunction->HasReturn();
        const auto paramsCount = pFunction->GetParamsCount();

        if (m_callValues.size() != paramsCount) {
            SR_ERROR("FluxRuntime::CallMethod() : method \"{}\" expects {} arguments, but {} were provided!", instruction.callable.function, paramsCount, m_callValues.size());
            execution.state = FluxExecutionState::Error;
            return false;
        }

        for (uint32_t i = 0; i < paramsCount; ++i) {
            m_callArguments.emplace_back(pFunction->GetArgumentData(*m_callValues[i], i));
        }

        if (hasReturn) {
            Reflection::Value result;
            if (!pFunction->IsReturnsReference()) {
                result = m_callResultPools[execution.instructionPointer]->Acquire();
                if (!result) {
                    SR_ERROR("FluxRuntime::CallMethod() : failed to acquire result storage! Method: {}", instruction.callable.function);
                    execution.state = FluxExecutionState::Error;
                    return false;
                }
            }
            pFunction->InvokeInto(*pCallable, m_callArguments.data(), result);
            if (pFunction->IsDontPack() && result && result.GetTypeInfo().kind == Reflection::TypeKind::Value) {
                GetResultRegister(execution) = result.IsRef() ?
                    *result.Cast<Reflection::Value>() : std::move(*result.Cast<Reflection::Value>());
            }
            else {
                GetResultRegister(execution) = std::move(result);
            }
        }
        else {
            pFunction->InvokeRaw(*pCallable, m_callArguments.data(), nullptr);
        }

        return true;
    }

    bool FluxRuntime::GetProperty(FluxExecution& execution, const FluxInstruction& instruction) {
        SR_TRACY_ZONE;

        /// приёмник получает ссылку на данные объекта, поэтому запись в регистр объекта
        /// уничтожила бы то, на что он ссылается
        if (instruction.operands[0] == instruction.operands[1]) SR_UNLIKELY_ATTRIBUTE {
            SR_ERROR("FluxRuntime::GetProperty() : object and destination registers must be different!");
            execution.state = FluxExecutionState::Error;
            return false;
        }

        SRClass* pOwner = nullptr;
        auto&& pProperty = FindProperty(execution, instruction, pOwner);
        if (!pProperty) SR_UNLIKELY_ATTRIBUTE {
            return false;
        }

        auto&& dstType = GetRegisterType(execution, instruction.operands[1]);
        auto&& dst = GetRegister(execution, instruction.operands[1], dstType, RegisterOperation::Write);
        dst = pProperty->Get(pOwner);

        return true;
    }

    bool FluxRuntime::SetProperty(FluxExecution& execution, const FluxInstruction& instruction) {
        SR_TRACY_ZONE;

        SRClass* pOwner = nullptr;
        auto&& pProperty = FindProperty(execution, instruction, pOwner);
        if (!pProperty) SR_UNLIKELY_ATTRIBUTE {
            return false;
        }

        if (pProperty->IsReadOnly()) SR_UNLIKELY_ATTRIBUTE {
            SR_ERROR("FluxRuntime::SetProperty() : property \"{}\" of class \"{}\" is read only!", instruction.callable.function, pOwner->GetMeta()->GetFactoryName());
            execution.state = FluxExecutionState::Error;
            return false;
        }

        auto&& valueType = GetRegisterType(execution, instruction.operands[1]);
        auto&& value = GetRegister(execution, instruction.operands[1], valueType, RegisterOperation::Read);
        if (!value.IsValid()) SR_UNLIKELY_ATTRIBUTE {
            SR_ERROR("FluxRuntime::SetProperty() : value for property \"{}\" is not set!", instruction.callable.function);
            execution.state = FluxExecutionState::Error;
            return false;
        }

        pProperty->Set(pOwner, value);
        pProperty->OnChanged(pOwner);

        return true;
    }

    const Reflection::Property* FluxRuntime::FindProperty(FluxExecution& execution, const FluxInstruction& instruction, SRClass*& pOwner) {
        auto&& objectType = GetRegisterType(execution, instruction.operands[0]);
        auto&& object = GetRegister(execution, instruction.operands[0], objectType, RegisterOperation::Read);

        pOwner = object.GetSRClass();
        if (!pOwner) {
            SR_ERROR("FluxRuntime::FindProperty() : object is null or is not a class! Property: \"{}\"", instruction.callable.function);
            execution.state = FluxExecutionState::Error;
            return nullptr;
        }

        auto&& pProperty = pOwner->GetMeta()->FindProperty(instruction.callable.function);
        if (!pProperty) {
            SR_ERROR("FluxRuntime::FindProperty() : property \"{}\" not found in class \"{}\"!", instruction.callable.function, pOwner->GetMeta()->GetFactoryName());
            execution.state = FluxExecutionState::Error;
            return nullptr;
        }

        return pProperty;
    }

    bool FluxRuntime::ForkExecution(FluxExecution& execution, const FluxInstruction& instruction) {
        SR_TRACY_ZONE;

        if (instruction.operands.empty()) SR_UNLIKELY_ATTRIBUTE {
            SR_ERROR("FluxRuntime::ForkExecution() : no branches provided!");
            execution.state = FluxExecutionState::Error;
            return false;
        }

        for (auto&& labelId : instruction.operands) {
            if (labelId >= m_program->labels.size()) SR_UNLIKELY_ATTRIBUTE {
                SR_ERROR("FluxRuntime::ForkExecution() : invalid label id {}!", labelId);
                execution.state = FluxExecutionState::Error;
                return false;
            }

            if (m_executions.size() + m_pendingExecutions.size() >= m_maxExecutions) {
                SR_ERROR("FluxRuntime::ForkExecution() : max executions {} reached!", m_maxExecutions);
                execution.state = FluxExecutionState::Error;
                return false;
            }

            /// потомок получает копию состояния родителя на момент выполнения инструкции и
            /// начинает с первой инструкции своей ветви - её счётчик ещё не сдвигался
            auto&& child = m_pendingExecutions.emplace_back(execution.Fork());
            child.instructionPointer = m_program->labels[labelId].instructionPointer;
        }

        return true;
    }

    void FluxRuntime::FlushPendingExecutions() {
        if (m_pendingExecutions.empty()) {
            return;
        }
        for (auto&& execution : m_pendingExecutions) {
            m_executions.emplace_back(std::move(execution));
        }
        m_pendingExecutions.clear();
    }

    Reflection::Value FluxRuntime::LoadFluxVariable(const FluxVariable& variable) {
        const Reflection::TypeInfo* pTypeInfo = Reflection::LoadTypeInfo(variable.type);
        if (!pTypeInfo || !pTypeInfo->IsResolved()) {
            SR_ERROR("FluxRuntime::LoadFluxVariable() : failed to load type info for \"{}\"!", variable.type);
            return Reflection::Value();
        }
        Reflection::Value value = Reflection::Value::CreateDefault(pTypeInfo);
        if (!variable.value.empty()) {
            JsonDeserializer deserializer;
            if (!deserializer.LoadFromStringView(variable.value)) {
                SR_ERROR("FluxRuntime::LoadFluxVariable() : failed to load value for \"{}\"! Value: {}", variable.type, variable.value);
                return Reflection::Value();
            }
            if (!Reflection::DeserializeValue(value, deserializer)) {
                SR_ERROR("FluxRuntime::LoadFluxVariable() : failed to deserialize value for \"{}\"! Value: {}", variable.type, variable.value);
                return Reflection::Value();
            }
        }
        return value;
    }

    void FluxRuntime::SetStorage(uint32_t index, const Reflection::Value& value) {
        if (index >= m_storage.size()) {
            SR_ERROR("FluxRuntime::SetStorage() : index {} out of bounds!", index);
            return;
        }
        m_storage[index] = value.Copy();
    }

    bool FluxRuntime::IsEmitted(StringView labelName) const {
        auto&& pIt = m_executions.find_if([labelName](const FluxExecution& execution) {
            return execution.emittedLabel == labelName;
        });
        return pIt != m_executions.end();
    }
}
