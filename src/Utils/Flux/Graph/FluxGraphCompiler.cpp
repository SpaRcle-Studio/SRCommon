//
// Created by Monika on 03.09.2026.
//

#include <Utils/Flux/Graph/FluxGraphCompiler.h>
#include <Utils/Flux/Graph/FluxGraphCompileContext.h>
#include <Utils/Flux/Graph/FluxGraph.h>
#include <Utils/Flux/Graph/FluxCompileUtils.h>
#include <Utils/Flux/IR/FluxProgram.h>
#include <Utils/Flux/IR/FluxProgramOptimizer.h>
#include <Utils/Common/EnumReflector.h>
#include <Utils/Memory/Allocator.h>
#include <Utils/Memory/MemoryLiterals.h>
#include <Utils/Profile/TracyContext.h>

namespace SR_FLUX_NS {
    FluxGraphCompiler::FluxGraphCompiler(const FluxGraph& graph)
        : m_graph(graph)
    {
        m_arithmeticObject = StringAtom("MathUtils");
        m_addFunction = StringAtom("SumInt");
        m_lessFunction = StringAtom("IsIntLess");
    }

    /// =================================================== Поток ======================================================

    void FluxGraphCompiler::CompileEventNode(FluxGraphCompileContext& context) const {
        auto&& program = *context.program;
        const uint32_t nodeId = context.nodeId;
        auto&& node = *m_graph.GetNode(nodeId);

        {
            /// имя метки является именем события: среда исполнения ищет точку входа именно по нему
            FluxLabel& label = program.labels.emplace_back();
            label.instructionPointer = static_cast<uint32_t>(program.instructions.size());
            label.name = String(program.allocator.Get());
            if (!node.GetName().empty()) {
                label.name += node.GetName().ToStringView();
            }
            else {
                FormatTo(label.name, "UnnamedEvent_Label_{}", program.labels.size() - 1);
            }
        }

        PopEntryArguments(context, nodeId, m_graph.GetMaxOutputPin(nodeId));

        CompileFlow(context, GetFlowTarget(nodeId, 0), FluxInvalidLabel);
    }

    void FluxGraphCompiler::CompileFunctionBody(FluxGraphCompileContext& context) const {
        auto&& function = *context.pFunction;

        const FluxGraphNode* pEntry = nullptr;
        for (auto&& node : m_graph.GetNodes()) {
            if (node.GetType() != FluxGraphNodeType::FunctionEntry) {
                continue;
            }
            if (pEntry) {
                SR_ERROR("FluxGraphCompiler::CompileFunctionBody() : function \"{}\" has several entry nodes!", function.GetName());
                context.hasErrors = true;
                return;
            }
            pEntry = &node;
        }

        if (!pEntry) {
            SR_ERROR("FluxGraphCompiler::CompileFunctionBody() : function \"{}\" has no entry node!", function.GetName());
            context.hasErrors = true;
            return;
        }

        context.ResetExecutionState();
        context.nodeId = pEntry->GetId();

        BindLabel(context, GetFunctionLabel(context, function.GetName()));

        PopEntryArguments(context, pEntry->GetId(), static_cast<uint32_t>(function.GetInputs().size()));

        const uint32_t endLabel = CreateLabel(context, "function_end");
        CompileFlow(context, GetFlowTarget(pEntry->GetId(), 0), endLabel);
        if (context.hasErrors) {
            return;
        }

        BindLabelFolded(context, endLabel);
        for (auto&& constantIndex : context.functionDefaultOutputs) {
            auto&& instruction = EmitInstruction(context, FluxOpcode::Push, pEntry->GetId());
            instruction.operands.emplace_back(static_cast<FluxRegisterId>(constantIndex));
        }
        EmitInstruction(context, FluxOpcode::Return, pEntry->GetId());
    }

    uint32_t FluxGraphCompiler::GetFunctionLabel(FluxGraphCompileContext& context, const StringAtom name) const {
        auto&& labels = *context.pFunctionLabels;
        if (auto&& pIt = labels.find(name); pIt != labels.end()) {
            return pIt->second;
        }

        auto&& program = *context.program;
        FluxLabel& label = program.labels.emplace_back();
        label.name = String(program.allocator.Get());
        FormatTo(label.name, "function_{}", name);
        label.instructionPointer = 0;

        const uint32_t labelIndex = static_cast<uint32_t>(program.labels.size() - 1);
        labels.emplace(name, labelIndex);
        return labelIndex;
    }

    bool FluxGraphCompiler::PushInputs(FluxGraphCompileContext& context, const uint32_t nodeId, const uint32_t count) const {
        for (uint32_t pin = 1; pin <= count; ++pin) {
            FluxValueRef value;
            if (auto&& pLink = m_graph.FindInputLink(nodeId, pin)) {
                value = EvaluateOutput(context, pLink->GetSourceNode(), pLink->GetSourcePin());
                if (context.hasErrors) {
                    return false;
                }
            }
            else {
                auto&& pIt = context.constantIndices.find(MakeFluxValueKey(nodeId, pin));
                if (pIt == context.constantIndices.end()) {
                    SR_ERROR("FluxGraphCompiler::PushInputs() : value of pin {} of node {} is missing!", pin, nodeId);
                    context.hasErrors = true;
                    return false;
                }
                value.sourceNode = nodeId;
                value.sourcePin = pin;
                value.operand = static_cast<FluxRegisterId>(pIt->second);
            }

            auto&& instruction = EmitInstruction(context, FluxOpcode::Push, nodeId);
            instruction.operands.emplace_back(value.operand);

            ReleaseValue(context, value);
        }
        return true;
    }

    uint32_t FluxGraphCompiler::CompileCallFunctionNode(FluxGraphCompileContext& context, const uint32_t nodeId) const {
        auto&& node = *m_graph.GetNode(nodeId);
        auto&& pFunction = context.pRoot ? context.pRoot->FindFunction(node.GetName()) : nullptr;
        if (!pFunction) {
            SR_ERROR("FluxGraphCompiler::CompileCallFunctionNode() : function \"{}\" of node {} is not found!", node.GetName(), nodeId);
            context.hasErrors = true;
            return FluxInvalidNode;
        }

        if (!PushInputs(context, nodeId, static_cast<uint32_t>(pFunction->GetInputs().size()))) {
            return FluxInvalidNode;
        }

        EmitJump(context, FluxOpcode::CallLabel, GetFunctionLabel(context, pFunction->GetName()), nodeId);

        PopEntryArguments(context, nodeId, static_cast<uint32_t>(pFunction->GetOutputs().size()));

        return GetFlowTarget(nodeId, 0);
    }

    uint32_t FluxGraphCompiler::CompileFunctionReturnNode(FluxGraphCompileContext& context, const uint32_t nodeId) const {
        if (!context.pFunction) {
            SR_ERROR("FluxGraphCompiler::CompileFunctionReturnNode() : node {} returns outside of a function!", nodeId);
            context.hasErrors = true;
            return FluxInvalidNode;
        }

        if (!PushInputs(context, nodeId, static_cast<uint32_t>(context.pFunction->GetOutputs().size()))) {
            return FluxInvalidNode;
        }

        EmitInstruction(context, FluxOpcode::Return, nodeId);
        context.flowTerminated = true;
        return FluxInvalidNode;
    }

    void FluxGraphCompiler::PopEntryArguments(FluxGraphCompileContext& context, const uint32_t nodeId, const uint32_t argumentCount) const {
        /// значения лежат в стеке в порядке передачи, поэтому снимаются с конца
        for (uint32_t pin = argumentCount; pin >= 1; --pin) {
            const uint64_t key = MakeFluxValueKey(nodeId, pin);
            const uint32_t useCount = GetUseCount(context, key);

            /// невостребованный аргумент просто снимается со стека в нулевой регистр
            FluxRegisterId destination = context.ToOperand(0);

            if (useCount > 0) {
                FluxValueRef value;
                value.sourceNode = nodeId;
                value.sourcePin = pin;
                value.registerIndex = context.AllocateRegister();
                value.operand = context.ToOperand(value.registerIndex);
                value.isRegister = true;
                value.loopDepth = context.loopDepth;

                context.materialized.emplace(key, value);
                context.pendingUses.emplace(key, useCount);

                destination = value.operand;
            }

            auto&& instruction = EmitInstruction(context, FluxOpcode::Pop, nodeId);
            instruction.operands.emplace_back(destination);
        }
    }

    void FluxGraphCompiler::CompileFlow(FluxGraphCompileContext& context, uint32_t nodeId, const uint32_t terminatorLabel) const {
        const uint32_t previousTerminator = context.terminatorLabel;
        context.terminatorLabel = terminatorLabel;
        context.flowTerminated = false;

        while (nodeId != FluxInvalidNode && !context.hasErrors) {
            /// узел, в который сходится несколько ветвей, компилируется один раз, а повторные
            /// приходы в него превращаются в переход. Это же снимает проблему циклов в потоке
            if (GetFlowInputCount(context, nodeId) > 1) {
                auto&& pIt = context.emittedLabels.find(nodeId);
                if (pIt != context.emittedLabels.end()) {
                    EmitJump(context, FluxOpcode::Jump, pIt->second, nodeId);
                    context.flowTerminated = true;
                    context.terminatorLabel = previousTerminator;
                    return;
                }
                /// код после метки исполняется всеми входящими путями, поэтому он не имеет права
                /// опираться на значения, вычисленные внутри текущей ветви - остальные пути
                /// приходят сюда переходом и соответствующие регистры не заполняли
                context.PruneToFlowSplitScope();
                const uint32_t labelIndex = CreateLabel(context, "merge");
                BindLabel(context, labelIndex);
                context.emittedLabels.emplace(nodeId, labelIndex);
            }

            context.nodeId = nodeId;
            nodeId = CompileNode(context);
        }

        if (!context.hasErrors && !context.flowTerminated) {
            if (terminatorLabel == FluxInvalidLabel) {
                EmitInstruction(context, FluxOpcode::Return, context.nodeId);
            }
            else {
                EmitJump(context, FluxOpcode::Jump, terminatorLabel, context.nodeId);
            }
            context.flowTerminated = true;
        }

        context.terminatorLabel = previousTerminator;
    }

    uint32_t FluxGraphCompiler::CompileNode(FluxGraphCompileContext& context) const {
        const uint32_t nodeId = context.nodeId;
        auto&& node = *m_graph.GetNode(nodeId);

        switch (node.GetType()) {
            case FluxGraphNodeType::Invoke:
                return CompileInvokeNode(context, nodeId);
            case FluxGraphNodeType::WriteVariable:
                return CompileWriteVariableNode(context, nodeId);
            case FluxGraphNodeType::WriteProperty:
                return CompileWritePropertyNode(context, nodeId);
            case FluxGraphNodeType::Branch:
                return CompileBranchNode(context, nodeId);
            case FluxGraphNodeType::For:
                return CompileForNode(context, nodeId);
            case FluxGraphNodeType::While:
                return CompileWhileNode(context, nodeId);
            case FluxGraphNodeType::Cast:
                return CompileCastNode(context, nodeId);
            case FluxGraphNodeType::Sequence:
                return CompileSequenceNode(context, nodeId);
            case FluxGraphNodeType::ParallelSequence:
                if (context.pFunction) {
                    SR_ERROR("FluxGraphCompiler::CompileNode() : parallel sequence {} is not allowed in function \"{}\"!", nodeId, context.pFunction->GetName());
                    context.hasErrors = true;
                    return FluxInvalidNode;
                }
                return CompileParallelSequenceNode(context, nodeId);
            case FluxGraphNodeType::CallFunction:
                return CompileCallFunctionNode(context, nodeId);
            case FluxGraphNodeType::FunctionReturn:
                return CompileFunctionReturnNode(context, nodeId);
            case FluxGraphNodeType::Native:
                SR_ERROR("FluxGraphCompiler::CompileNode() : native node {} has no implementation in the logic backend!", nodeId);
                context.hasErrors = true;
                return FluxInvalidNode;
            case FluxGraphNodeType::Event:
            case FluxGraphNodeType::FunctionEntry:
                SR_ERROR("FluxGraphCompiler::CompileNode() : entry node {} cannot be a target of the execution flow!", nodeId);
                context.hasErrors = true;
                return FluxInvalidNode;
            case FluxGraphNodeType::Evaluate:
            case FluxGraphNodeType::Constant:
            case FluxGraphNodeType::ReadVariable:
            case FluxGraphNodeType::ReadProperty:
                SR_ERROR("FluxGraphCompiler::CompileNode() : pure node {} cannot be a part of the execution flow!", nodeId);
                context.hasErrors = true;
                return FluxInvalidNode;
            default:
                SRHalt("FluxGraphCompiler::CompileNode() : unhandled node type!");
                context.hasErrors = true;
                return FluxInvalidNode;
        }
    }

    uint32_t FluxGraphCompiler::CompileInvokeNode(FluxGraphCompileContext& context, const uint32_t nodeId) const {
        if (!CompileCall(context, nodeId, GetCallObjectPin(FluxGraphNodeType::Invoke))) {
            return FluxInvalidNode;
        }

        /// у метода без возвращаемого значения первый выходной пин занят выходным аргументом,
        /// который материализован самим вызовом
        if (!HasFluxResultPin(FluxGraphNodeType::Invoke, m_graph.GetNode(nodeId)->GetCallable().FindMethodMeta())) {
            return GetFlowTarget(nodeId, 0);
        }

        /// возвращаемое значение среда исполнения кладёт в нулевой регистр, поэтому оно
        /// переносится в собственный регистр только если у него есть потребители
        const uint64_t key = MakeFluxValueKey(nodeId, 1);
        if (const uint32_t useCount = GetUseCount(context, key); useCount > 0) {
            FluxValueRef result;
            result.sourceNode = nodeId;
            result.sourcePin = 1;
            result.registerIndex = context.AllocateRegister();
            result.operand = context.ToOperand(result.registerIndex);
            result.isRegister = true;
            result.loopDepth = context.loopDepth;

            EmitBinary(context, FluxOpcode::Move, context.ToOperand(0), result.operand, nodeId);

            context.materialized.emplace(key, result);
            context.pendingUses.emplace(key, useCount);
        }

        return GetFlowTarget(nodeId, 0);
    }

    uint32_t FluxGraphCompiler::CompileWriteVariableNode(FluxGraphCompileContext& context, const uint32_t nodeId) const {
        auto&& node = *m_graph.GetNode(nodeId);

        auto&& pStorageIt = context.storageIndices.find(node.GetName());
        if (pStorageIt == context.storageIndices.end()) {
            SR_ERROR("FluxGraphCompiler::CompileWriteVariableNode() : unknown variable \"{}\"!", node.GetName());
            context.hasErrors = true;
            return FluxInvalidNode;
        }

        auto&& pValueLink = m_graph.FindInputLink(nodeId, 1);
        if (!pValueLink) {
            SR_ERROR("FluxGraphCompiler::CompileWriteVariableNode() : value pin of node {} is not connected!", nodeId);
            context.hasErrors = true;
            return FluxInvalidNode;
        }

        const FluxValueRef value = EvaluateOutput(context, pValueLink->GetSourceNode(), pValueLink->GetSourcePin());
        if (context.hasErrors) {
            return FluxInvalidNode;
        }

        const auto destination = static_cast<FluxRegisterId>(context.program->constants.size() + pStorageIt->second);
        EmitBinary(context, FluxOpcode::Copy, value.operand, destination, nodeId);
        ReleaseValue(context, value);

        return GetFlowTarget(nodeId, 0);
    }

    uint32_t FluxGraphCompiler::CompileWritePropertyNode(FluxGraphCompileContext& context, const uint32_t nodeId) const {
        auto&& node = *m_graph.GetNode(nodeId);

        if (node.GetCallable().object.empty() || node.GetCallable().function.empty()) {
            SR_ERROR("FluxGraphCompiler::CompileWritePropertyNode() : property of node {} is not specified!", nodeId);
            context.hasErrors = true;
            return FluxInvalidNode;
        }

        auto&& pObjectLink = m_graph.FindInputLink(nodeId, 1);
        auto&& pValueLink = m_graph.FindInputLink(nodeId, 2);
        if (!pObjectLink || !pValueLink) {
            SR_ERROR("FluxGraphCompiler::CompileWritePropertyNode() : object or value pin of node {} is not connected!", nodeId);
            context.hasErrors = true;
            return FluxInvalidNode;
        }

        FluxValueRef object = EvaluateOutput(context, pObjectLink->GetSourceNode(), pObjectLink->GetSourcePin());
        if (context.hasErrors) {
            return FluxInvalidNode;
        }

        /// выходной пин публикует объект после записи. Копия константы и так принадлежит узлу,
        /// поэтому публикуется она сама, а иначе - ссылка на исходный объект
        const uint64_t outputKey = MakeFluxValueKey(nodeId, 1);
        const uint32_t outputUseCount = GetUseCount(context, outputKey);
        const bool isCopied = IsConstantBacked(context, object);

        /// константа не должна меняться - запись идёт в её копию, принадлежащую узлу
        if (isCopied) {
            FluxValueRef copy;
            copy.sourceNode = nodeId;
            copy.sourcePin = 1;
            copy.registerIndex = context.AllocateRegister();
            copy.operand = context.ToOperand(copy.registerIndex);
            copy.isRegister = true;
            copy.loopDepth = context.loopDepth;

            EmitBinary(context, FluxOpcode::Copy, object.operand, copy.operand, nodeId);
            ReleaseValue(context, object);

            /// к потребителям выходного пина добавляется владеющее использование самого узла
            context.materialized.emplace(outputKey, copy);
            context.pendingUses.emplace(outputKey, outputUseCount + 1);

            object = copy;
        }

        const FluxValueRef value = EvaluateOutput(context, pValueLink->GetSourceNode(), pValueLink->GetSourcePin());
        if (context.hasErrors) {
            return FluxInvalidNode;
        }

        {
            auto&& instruction = EmitInstruction(context, FluxOpcode::SetProperty, nodeId);
            instruction.callable = node.GetCallable();
            instruction.operands.reserve(2);
            instruction.operands.emplace_back(object.operand);
            instruction.operands.emplace_back(value.operand);
        }

        ReleaseValue(context, value);

        if (!isCopied && outputUseCount > 0) {
            FluxValueRef output;
            output.sourceNode = nodeId;
            output.sourcePin = 1;
            output.registerIndex = context.AllocateRegister();
            output.operand = context.ToOperand(output.registerIndex);
            output.isRegister = true;
            output.loopDepth = context.loopDepth;

            EmitBinary(context, FluxOpcode::Ref, object.operand, output.operand, nodeId);

            /// выход ссылается на данные объекта, поэтому использование объекта переходит к выходу
            /// и возвращается вместе с ним - до этого регистр объекта не будет переиспользован
            context.materialized.emplace(outputKey, output);
            context.pendingUses.emplace(outputKey, outputUseCount);
            context.propertyOwners[outputKey] = object;
        }
        else {
            ReleaseValue(context, object);
        }

        return GetFlowTarget(nodeId, 0);
    }

    uint32_t FluxGraphCompiler::CompileBranchNode(FluxGraphCompileContext& context, const uint32_t nodeId) const {
        const FluxValueRef condition = EvaluateCondition(context, nodeId, 1);
        if (context.hasErrors) {
            return FluxInvalidNode;
        }

        const uint32_t trueLabel = CreateLabel(context, "branch_true");
        EmitJump(context, FluxOpcode::Branch, trueLabel, nodeId);
        ReleaseValue(context, condition);

        const uint32_t terminator = context.terminatorLabel;

        /// ветви являются альтернативными путями исполнения, поэтому вторая ветвь компилируется
        /// с тем же состоянием распределителя и переиспользует те же регистры
        const FluxRegisterSnapshot snapshot = context.SaveState();

        context.EnterFlowSplit();

        CompileFlow(context, GetFlowTarget(nodeId, 1), terminator);

        context.RestoreState(snapshot);

        BindLabel(context, trueLabel);
        CompileFlow(context, GetFlowTarget(nodeId, 0), terminator);

        context.LeaveFlowSplit();

        context.flowTerminated = true;
        return FluxInvalidNode;
    }

    uint32_t FluxGraphCompiler::CompileWhileNode(FluxGraphCompileContext& context, const uint32_t nodeId) const {
        const uint32_t headLabel = CreateLabel(context, "while_head");
        const uint32_t bodyLabel = CreateLabel(context, "while_body");
        const uint32_t endLabel = CreateLabel(context, "while_end");

        /// область цикла открывается до вычисления условия: условие пересчитывается на каждой
        /// итерации, поэтому значения, вычисленные снаружи, не должны освобождаться внутри
        PushLoopScope(context);
        context.EnterFlowSplit();

        BindLabel(context, headLabel);

        const FluxValueRef condition = EvaluateCondition(context, nodeId, 1);
        if (context.hasErrors) {
            return FluxInvalidNode;
        }

        EmitJump(context, FluxOpcode::Branch, bodyLabel, nodeId);
        ReleaseValue(context, condition);
        EmitJump(context, FluxOpcode::Jump, endLabel, nodeId);

        BindLabel(context, bodyLabel);
        CompileFlow(context, GetFlowTarget(nodeId, 0), headLabel);

        BindLabel(context, endLabel);
        context.LeaveFlowSplit();
        PopLoopScope(context);

        /// тело цикла завершено собственным переходом, но поток продолжается после цикла
        context.flowTerminated = false;

        return GetFlowTarget(nodeId, 1);
    }

    uint32_t FluxGraphCompiler::CompileForNode(FluxGraphCompileContext& context, const uint32_t nodeId) const {
        auto&& pFromLink = m_graph.FindInputLink(nodeId, 1);
        auto&& pToLink = m_graph.FindInputLink(nodeId, 2);

        if (!pFromLink || !pToLink) {
            SR_ERROR("FluxGraphCompiler::CompileForNode() : range pins of node {} are not connected!", nodeId);
            context.hasErrors = true;
            return FluxInvalidNode;
        }

        /// счётчик живёт в собственном регистре всё время работы цикла
        const FluxValueRef from = EvaluateOutput(context, pFromLink->GetSourceNode(), pFromLink->GetSourcePin());
        if (context.hasErrors) {
            return FluxInvalidNode;
        }

        FluxValueRef index;
        index.sourceNode = nodeId;
        index.sourcePin = 2;
        index.registerIndex = context.AllocateRegister();
        index.operand = context.ToOperand(index.registerIndex);
        index.isRegister = true;
        index.loopDepth = context.loopDepth;

        EmitBinary(context, FluxOpcode::Copy, from.operand, index.operand, nodeId);
        ReleaseValue(context, from);

        const FluxValueRef to = EvaluateOutput(context, pToLink->GetSourceNode(), pToLink->GetSourcePin());
        if (context.hasErrors) {
            return FluxInvalidNode;
        }

        FluxValueRef step;
        if (auto&& pStepLink = m_graph.FindInputLink(nodeId, 3)) {
            step = EvaluateOutput(context, pStepLink->GetSourceNode(), pStepLink->GetSourcePin());
            if (context.hasErrors) {
                return FluxInvalidNode;
            }
        }
        else {
            auto&& pConstantIt = context.constantIndices.find(MakeFluxValueKey(nodeId, 3));
            if (pConstantIt == context.constantIndices.end()) {
                SR_ERROR("FluxGraphCompiler::CompileForNode() : default step of node {} is missing!", nodeId);
                context.hasErrors = true;
                return FluxInvalidNode;
            }
            step.sourceNode = nodeId;
            step.sourcePin = 3;
            step.operand = static_cast<FluxRegisterId>(pConstantIt->second);
        }

        /// счётчик освобождается вручную после цикла, поэтому к числу его потребителей
        /// добавляется одно "владеющее" использование
        const uint64_t indexKey = MakeFluxValueKey(nodeId, 2);
        context.materialized.emplace(indexKey, index);
        context.pendingUses.emplace(indexKey, GetUseCount(context, indexKey) + 1);

        const uint32_t headLabel = CreateLabel(context, "for_head");
        const uint32_t bodyLabel = CreateLabel(context, "for_body");
        const uint32_t stepLabel = CreateLabel(context, "for_step");
        const uint32_t endLabel = CreateLabel(context, "for_end");

        PushLoopScope(context);
        context.EnterFlowSplit();

        BindLabel(context, headLabel);
        {
            auto&& instruction = EmitInstruction(context, FluxOpcode::Call, nodeId);
            instruction.callable.object = m_arithmeticObject;
            instruction.callable.function = m_lessFunction;
            instruction.operands.reserve(2);
            instruction.operands.emplace_back(index.operand);
            instruction.operands.emplace_back(to.operand);
        }
        EmitJump(context, FluxOpcode::Branch, bodyLabel, nodeId);
        EmitJump(context, FluxOpcode::Jump, endLabel, nodeId);

        BindLabel(context, bodyLabel);
        CompileFlow(context, GetFlowTarget(nodeId, 0), stepLabel);

        BindLabel(context, stepLabel);
        {
            auto&& instruction = EmitInstruction(context, FluxOpcode::Call, nodeId);
            instruction.callable.object = m_arithmeticObject;
            instruction.callable.function = m_addFunction;
            instruction.operands.reserve(2);
            instruction.operands.emplace_back(index.operand);
            instruction.operands.emplace_back(step.operand);
        }
        EmitBinary(context, FluxOpcode::Move, context.ToOperand(0), index.operand, nodeId);
        EmitJump(context, FluxOpcode::Jump, headLabel, nodeId);

        BindLabel(context, endLabel);
        context.LeaveFlowSplit();
        PopLoopScope(context);

        ReleaseValue(context, to);
        ReleaseValue(context, step);
        ReleaseValue(context, index);

        /// тело цикла завершено собственным переходом, но поток продолжается после цикла
        context.flowTerminated = false;

        return GetFlowTarget(nodeId, 1);
    }

    uint32_t FluxGraphCompiler::CompileCastNode(FluxGraphCompileContext& context, const uint32_t nodeId) const {
        auto&& node = *m_graph.GetNode(nodeId);

        if (node.GetName().empty()) {
            SR_ERROR("FluxGraphCompiler::CompileCastNode() : target type of node {} is not specified!", nodeId);
            context.hasErrors = true;
            return FluxInvalidNode;
        }

        auto&& pObjectLink = m_graph.FindInputLink(nodeId, 1);
        if (!pObjectLink) {
            SR_ERROR("FluxGraphCompiler::CompileCastNode() : object pin of node {} is not connected!", nodeId);
            context.hasErrors = true;
            return FluxInvalidNode;
        }

        const FluxValueRef object = EvaluateOutput(context, pObjectLink->GetSourceNode(), pObjectLink->GetSourcePin());
        if (context.hasErrors) {
            return FluxInvalidNode;
        }

        /// приведённое значение переносится в собственный регистр только если у него есть
        /// потребители, иначе оно кладётся в нулевой регистр и сразу затирается признаком успеха
        const uint64_t key = MakeFluxValueKey(nodeId, 2);
        const uint32_t useCount = GetUseCount(context, key);

        FluxRegisterId destination = context.ToOperand(0);

        if (useCount > 0) {
            FluxValueRef result;
            result.sourceNode = nodeId;
            result.sourcePin = 2;
            result.registerIndex = context.AllocateRegister();
            result.operand = context.ToOperand(result.registerIndex);
            result.isRegister = true;
            result.loopDepth = context.loopDepth;

            context.materialized.emplace(key, result);
            context.pendingUses.emplace(key, useCount);

            destination = result.operand;
        }

        {
            auto&& instruction = EmitInstruction(context, FluxOpcode::Cast, nodeId);
            /// целевой тип разрешается средой исполнения по имени через FluxUtils::Cast
            instruction.callable.object = node.GetName();
            instruction.operands.reserve(2);
            instruction.operands.emplace_back(object.operand);
            instruction.operands.emplace_back(destination);
        }

        ReleaseValue(context, object);

        const uint32_t successLabel = CreateLabel(context, "cast_success");
        EmitJump(context, FluxOpcode::Branch, successLabel, nodeId);

        const uint32_t terminator = context.terminatorLabel;

        /// ветви являются альтернативными путями исполнения, поэтому вторая ветвь компилируется
        /// с тем же состоянием распределителя и переиспользует те же регистры
        const FluxRegisterSnapshot snapshot = context.SaveState();

        context.EnterFlowSplit();

        CompileFlow(context, GetFlowTarget(nodeId, 1), terminator);

        context.RestoreState(snapshot);

        BindLabel(context, successLabel);
        CompileFlow(context, GetFlowTarget(nodeId, 0), terminator);

        context.LeaveFlowSplit();

        context.flowTerminated = true;
        return FluxInvalidNode;
    }

    Vector<uint32_t> FluxGraphCompiler::CollectSequenceSteps(const uint32_t nodeId) const {
        Vector<uint32_t> steps;
        const uint32_t maxPin = m_graph.GetMaxOutputPin(nodeId);
        for (uint32_t pin = 0; pin <= maxPin; ++pin) {
            /// неподключенный пин шагом не является - редактор всегда показывает один свободный
            if (m_graph.FindOutputLink(nodeId, pin)) {
                steps.emplace_back(pin);
            }
        }
        return steps;
    }

    uint32_t FluxGraphCompiler::CompileSequenceNode(FluxGraphCompileContext& context, const uint32_t nodeId) const {
        const Vector<uint32_t> steps = CollectSequenceSteps(nodeId);

        /// у узла без подключенных шагов делать нечего - поток завершается снаружи
        if (steps.empty()) {
            return FluxInvalidNode;
        }

        const uint32_t terminator = context.terminatorLabel;

        /// шаг может завершиться несколькими путями, поэтому начало следующего шага является
        /// точкой слияния: значения, вычисленные внутри шага, до неё не доживают. Чистые узлы
        /// поэтому пересчитываются в каждом шаге заново и снова потребляют значения, вычисленные
        /// до узла. Счётчик использований учитывает связь лишь один раз, так что такие значения
        /// не должны освобождаться внутри шагов - их освобождения откладываются, как в цикле
        PushLoopScope(context);
        context.EnterFlowSplit();

        for (uint32_t i = 0; i < steps.size(); ++i) {
            const bool isLast = i + 1 == steps.size();

            /// последний шаг продолжает поток узла, остальные - следующий шаг
            const uint32_t stepTerminator = isLast ? terminator : CreateLabel(context, "sequence_step");

            CompileFlow(context, GetFlowTarget(nodeId, steps[i]), stepTerminator);
            if (context.hasErrors) {
                context.LeaveFlowSplit();
                PopLoopScope(context);
                return FluxInvalidNode;
            }

            if (!isLast) {
                context.PruneToFlowSplitScope();
                BindLabelFolded(context, stepTerminator);
            }
        }

        context.LeaveFlowSplit();
        PopLoopScope(context);

        /// последний шаг уже завершил цепочку сам
        context.flowTerminated = true;
        return FluxInvalidNode;
    }

    uint32_t FluxGraphCompiler::CompileParallelSequenceNode(FluxGraphCompileContext& context, const uint32_t nodeId) const {
        const Vector<uint32_t> steps = CollectSequenceSteps(nodeId);

        if (steps.empty()) {
            return FluxInvalidNode;
        }

        Vector<uint32_t> labels;
        labels.reserve(steps.size());
        for (uint32_t i = 0; i < steps.size(); ++i) {
            labels.emplace_back(CreateLabel(context, "parallel_branch"));
        }

        {
            auto&& instruction = EmitInstruction(context, FluxOpcode::Fork, nodeId);
            instruction.operands.reserve(labels.size());
            for (auto&& labelIndex : labels) {
                instruction.operands.emplace_back(static_cast<FluxRegisterId>(labelIndex));
            }
        }

        const uint32_t terminator = context.terminatorLabel;

        /// родитель ветви не исполняет - он продолжает свой путь. Продолжать здесь нечем, у узла
        /// нет пина продолжения, поэтому путь родителя на этом заканчивается
        if (terminator == FluxInvalidLabel) {
            EmitInstruction(context, FluxOpcode::Return, nodeId);
        }
        else {
            EmitJump(context, FluxOpcode::Jump, terminator, nodeId);
        }

        /// ветви исполняются каждая в своей копии состояния, поэтому они, как и альтернативные
        /// пути ветвления, компилируются с одним и тем же состоянием распределителя
        const FluxRegisterSnapshot snapshot = context.SaveState();

        context.EnterFlowSplit();

        for (uint32_t i = 0; i < steps.size(); ++i) {
            context.RestoreState(snapshot);
            BindLabel(context, labels[i]);
            /// ветвь является самостоятельным исполнением: дойдя до конца своей цепочки, она
            /// обязана завершиться, а не продолжить код родителя
            CompileFlow(context, GetFlowTarget(nodeId, steps[i]), FluxInvalidLabel);
            if (context.hasErrors) {
                break;
            }
        }

        context.LeaveFlowSplit();
        context.RestoreState(snapshot);

        context.flowTerminated = true;
        return FluxInvalidNode;
    }

    /// =================================================== Значения ===================================================

    uint32_t FluxGraphCompiler::GetCallArgumentCount(const uint32_t nodeId, const uint32_t firstArgumentPin, const Reflection::Method* pMethod) const {
        /// сигнатура метода является источником истины: у выходного аргумента входной пин может
        /// быть не подключен, поэтому по связям его количество не восстановить
        if (pMethod) {
            return pMethod->GetParamsCount();
        }
        const uint32_t maxPin = m_graph.GetMaxInputPin(nodeId);
        return maxPin >= firstArgumentPin ? (maxPin - firstArgumentPin) + 1 : 0;
    }

    FluxValueRef FluxGraphCompiler::MaterializeOutArgument(FluxGraphCompileContext& context, const uint32_t nodeId, const uint32_t outputPin, const FluxValueRef& source) const {
        /// значение свойства передаётся по ссылке: метод изменяет само свойство объекта. Регистр
        /// свойства (а через него и объекта) удерживается, пока жив выходной аргумент. Свойство
        /// константы менять нельзя, поэтому оно, как и сама константа, копируется
        const bool isProperty = source.isRegister && context.propertyOwners.contains(MakeFluxValueKey(source.sourceNode, source.sourcePin)) &&
            !IsConstantBacked(context, source);

        /// источник больше не понадобится. Если это был временный регистр, у которого вызов был
        /// последним потребителем, то распределитель вернёт его же и копия не понадобится
        if (!isProperty) {
            ReleaseValue(context, source);
        }

        FluxValueRef output;
        output.sourceNode = nodeId;
        output.sourcePin = outputPin;
        output.registerIndex = context.AllocateRegister();
        output.operand = context.ToOperand(output.registerIndex);
        output.isRegister = true;
        output.loopDepth = context.loopDepth;

        /// метод изменяет аргумент прямо в переданной ячейке, поэтому она обязана принадлежать
        /// узлу: константы неизменяемы, а значение, у которого остались другие потребители,
        /// портить нельзя
        const uint64_t key = MakeFluxValueKey(nodeId, outputPin);

        if (isProperty) {
            EmitBinary(context, FluxOpcode::Ref, source.operand, output.operand, nodeId);
            context.propertyOwners[key] = source;
        }
        else if (output.operand != source.operand) {
            EmitBinary(context, FluxOpcode::Copy, source.operand, output.operand, nodeId);
        }

        context.materialized.emplace(key, output);
        /// к потребителям добавляется одно владеющее использование: регистр освобождает сам узел
        /// сразу после вызова, даже если значение никто не читает
        context.pendingUses.emplace(key, GetUseCount(context, key) + 1);

        return output;
    }

    bool FluxGraphCompiler::CompileCall(FluxGraphCompileContext& context, const uint32_t nodeId, const uint32_t objectPin) const {
        auto&& node = *m_graph.GetNode(nodeId);

        /// объект синглтона в инструкцию не передаётся - среда исполнения разрешит его по имени,
        /// поэтому пин объекта у такого вызова занят первым аргументом. У остальных вызовов
        /// неподключенный пин объекта тоже не даёт операнда, и вызов разрешается по имени
        const bool isSingleton = IsSingletonCallable(node.GetCallable());
        const uint32_t firstArgumentPin = isSingleton ? objectPin : objectPin + 1;

        auto&& pObjectLink = isSingleton ? nullptr : m_graph.FindInputLink(nodeId, objectPin);

        FluxValueRef object;
        if (pObjectLink) {
            object = EvaluateOutput(context, pObjectLink->GetSourceNode(), pObjectLink->GetSourcePin());
            if (context.hasErrors) {
                return false;
            }
        }

        auto&& pMethod = node.GetCallable().FindMethodMeta();
        const uint32_t argumentCount = GetCallArgumentCount(nodeId, firstArgumentPin, pMethod);

        Vector<FluxValueRef> arguments;
        Vector<uint32_t> outputPins;
        arguments.reserve(argumentCount);
        outputPins.reserve(argumentCount);

        for (uint32_t param = 0; param < argumentCount; ++param) {
            const uint32_t pin = firstArgumentPin + param;
            const uint32_t outputPin = GetFluxOutArgumentPin(node.GetType(), pMethod, param);

            if (auto&& pArgumentLink = m_graph.FindInputLink(nodeId, pin)) {
                arguments.emplace_back(EvaluateOutput(context, pArgumentLink->GetSourceNode(), pArgumentLink->GetSourcePin()));
                if (context.hasErrors) {
                    return false;
                }
            }
            else if (outputPin != FluxInvalidPin) {
                /// значение по умолчанию для неподключенного выходного аргумента подготовлено
                /// проходом CollectConstants
                auto&& pConstantIt = context.constantIndices.find(MakeFluxValueKey(nodeId, pin));
                if (pConstantIt == context.constantIndices.end()) {
                    SR_ERROR("FluxGraphCompiler::CompileCall() : default value of argument pin {} of node {} is missing!", pin, nodeId);
                    context.hasErrors = true;
                    return false;
                }
                FluxValueRef argument;
                argument.sourceNode = nodeId;
                argument.sourcePin = pin;
                argument.operand = static_cast<FluxRegisterId>(pConstantIt->second);
                argument.loopDepth = context.loopDepth;
                arguments.emplace_back(argument);
            }
            else {
                SR_ERROR("FluxGraphCompiler::CompileCall() : argument pin {} of node {} is not connected!", pin, nodeId);
                context.hasErrors = true;
                return false;
            }

            outputPins.emplace_back(outputPin);
        }

        /// выходные аргументы переносятся в собственные регистры узла до вызова: инструкция
        /// получит уже те операнды, которые метод имеет право изменить
        for (uint32_t param = 0; param < arguments.size(); ++param) {
            if (outputPins[param] != FluxInvalidPin) {
                arguments[param] = MaterializeOutArgument(context, nodeId, outputPins[param], arguments[param]);
            }
        }

        {
            auto&& instruction = EmitInstruction(context, FluxOpcode::Call, nodeId);
            instruction.callable = node.GetCallable();
            instruction.operands.reserve(arguments.size() + (pObjectLink ? 1 : 0));
            if (pObjectLink) {
                instruction.operands.emplace_back(object.operand);
            }
            for (auto&& argument : arguments) {
                instruction.operands.emplace_back(argument.operand);
            }
        }

        if (pObjectLink) {
            ReleaseValue(context, object);
        }
        /// у выходного аргумента освобождается его собственное владеющее использование,
        /// у обычного - использование, созданное связью
        for (auto&& argument : arguments) {
            ReleaseValue(context, argument);
        }

        return true;
    }

    FluxValueRef FluxGraphCompiler::EvaluateOutput(FluxGraphCompileContext& context, const uint32_t nodeId, const uint32_t pinIndex) const {
        const uint64_t key = MakeFluxValueKey(nodeId, pinIndex);

        /// значение, вычисленное ранее, переиспользуется - общие подграфы вычисляются один раз
        if (auto&& pIt = context.materialized.find(key); pIt != context.materialized.end()) {
            return pIt->second;
        }

        auto&& node = *m_graph.GetNode(nodeId);

        FluxValueRef result;
        result.sourceNode = nodeId;
        result.sourcePin = pinIndex;
        result.loopDepth = context.loopDepth;

        switch (node.GetType()) {
            case FluxGraphNodeType::Constant: {
                /// константы адресуются напрямую и регистр не занимают
                auto&& pIt = context.constantIndices.find(key);
                if (pIt == context.constantIndices.end()) {
                    SR_ERROR("FluxGraphCompiler::EvaluateOutput() : constant of node {} is missing!", nodeId);
                    context.hasErrors = true;
                    return {};
                }
                result.operand = static_cast<FluxRegisterId>(pIt->second);
                return result;
            }
            case FluxGraphNodeType::ReadVariable: {
                /// переменные адресуются напрямую в хранилище и регистр не занимают
                auto&& pIt = context.storageIndices.find(node.GetName());
                if (pIt == context.storageIndices.end()) {
                    SR_ERROR("FluxGraphCompiler::EvaluateOutput() : unknown variable \"{}\"!", node.GetName());
                    context.hasErrors = true;
                    return {};
                }
                result.operand = static_cast<FluxRegisterId>(context.program->constants.size() + pIt->second);
                return result;
            }
            case FluxGraphNodeType::ReadProperty:
                return EvaluateProperty(context, nodeId);
            case FluxGraphNodeType::Evaluate: {
                if (context.evaluationStack.find(key) != context.evaluationStack.end()) {
                    SR_ERROR("FluxGraphCompiler::EvaluateOutput() : node {} is a part of a cyclic dependency!", nodeId);
                    context.hasErrors = true;
                    return {};
                }
                context.evaluationStack.emplace_back(key);
                const bool compiled = CompileCall(context, nodeId, GetCallObjectPin(FluxGraphNodeType::Evaluate));
                context.evaluationStack.pop_back();
                if (!compiled) {
                    return {};
                }

                /// вызов компилируется один раз, поэтому результат забирается из нулевого регистра
                /// сразу - даже если запрошен был выходной аргумент. Иначе чтение результата после
                /// чтения аргумента скомпилировало бы вызов повторно
                const uint64_t resultKey = MakeFluxValueKey(nodeId, 0);
                const uint32_t resultUseCount = GetUseCount(context, resultKey);

                if (HasFluxResultPin(FluxGraphNodeType::Evaluate, node.GetCallable().FindMethodMeta()) &&
                    !context.materialized.contains(resultKey) &&
                    (key == resultKey || resultUseCount > 0)
                ) {
                    FluxValueRef resultValue;
                    resultValue.sourceNode = nodeId;
                    resultValue.sourcePin = 0;
                    resultValue.registerIndex = context.AllocateRegister();
                    resultValue.operand = context.ToOperand(resultValue.registerIndex);
                    resultValue.isRegister = true;
                    resultValue.loopDepth = context.loopDepth;

                    /// результат вызова лежит в нулевом регистре и будет затёрт следующим вызовом
                    EmitBinary(context, FluxOpcode::Move, context.ToOperand(0), resultValue.operand, nodeId);

                    context.materialized.emplace(resultKey, resultValue);
                    context.pendingUses.emplace(resultKey, SR_MAX(resultUseCount, 1u));
                }

                /// выходной аргумент материализован самим вызовом
                if (auto&& pIt = context.materialized.find(key); pIt != context.materialized.end()) {
                    return pIt->second;
                }

                SR_ERROR("FluxGraphCompiler::EvaluateOutput() : output pin {} of node {} is not produced by the call!", pinIndex, nodeId);
                context.hasErrors = true;
                return {};
            }
            default:
                SR_ERROR("FluxGraphCompiler::EvaluateOutput() : value of node {} is used before it is produced!", nodeId);
                context.hasErrors = true;
                return {};
        }
    }

    FluxValueRef FluxGraphCompiler::EvaluateProperty(FluxGraphCompileContext& context, const uint32_t nodeId) const {
        auto&& node = *m_graph.GetNode(nodeId);
        const uint64_t key = MakeFluxValueKey(nodeId, 0);

        if (node.GetCallable().object.empty() || node.GetCallable().function.empty()) {
            SR_ERROR("FluxGraphCompiler::EvaluateProperty() : property of node {} is not specified!", nodeId);
            context.hasErrors = true;
            return {};
        }

        auto&& pObjectLink = m_graph.FindInputLink(nodeId, 0);
        if (!pObjectLink) {
            SR_ERROR("FluxGraphCompiler::EvaluateProperty() : object pin of node {} is not connected!", nodeId);
            context.hasErrors = true;
            return {};
        }

        if (context.evaluationStack.find(key) != context.evaluationStack.end()) {
            SR_ERROR("FluxGraphCompiler::EvaluateProperty() : node {} is a part of a cyclic dependency!", nodeId);
            context.hasErrors = true;
            return {};
        }
        context.evaluationStack.emplace_back(key);
        const FluxValueRef object = EvaluateOutput(context, pObjectLink->GetSourceNode(), pObjectLink->GetSourcePin());
        context.evaluationStack.pop_back();
        if (context.hasErrors) {
            return {};
        }

        /// использование объекта не освобождается здесь, а переходит к значению свойства и
        /// возвращается вместе с ним - до этого регистр объекта не достанется никому другому
        FluxValueRef result;
        result.sourceNode = nodeId;
        result.sourcePin = 0;
        result.registerIndex = context.AllocateRegister();
        result.operand = context.ToOperand(result.registerIndex);
        result.isRegister = true;
        result.loopDepth = context.loopDepth;

        {
            auto&& instruction = EmitInstruction(context, FluxOpcode::Property, nodeId);
            instruction.callable = node.GetCallable();
            instruction.operands.reserve(2);
            instruction.operands.emplace_back(object.operand);
            instruction.operands.emplace_back(result.operand);
        }

        context.materialized.emplace(key, result);
        context.pendingUses.emplace(key, SR_MAX(GetUseCount(context, key), 1u));
        context.propertyOwners[key] = object;

        return result;
    }

    FluxValueRef FluxGraphCompiler::EvaluateCondition(FluxGraphCompileContext& context, const uint32_t nodeId, const uint32_t pinIndex) const {
        auto&& pLink = m_graph.FindInputLink(nodeId, pinIndex);
        if (!pLink) {
            SR_ERROR("FluxGraphCompiler::EvaluateCondition() : condition pin of node {} is not connected!", nodeId);
            context.hasErrors = true;
            return {};
        }

        const uint32_t sourceNode = pLink->GetSourceNode();
        const uint32_t sourcePin = pLink->GetSourcePin();
        const uint64_t key = MakeFluxValueKey(sourceNode, sourcePin);

        /// условие читается средой исполнения из нулевого регистра. Если оно вычисляется чистым
        /// вызовом с единственным потребителем, то результат уже находится там - регистр не нужен.
        /// Выходной аргумент такого вызова лежит в собственном регистре, поэтому для него путь
        /// не годится
        auto&& pSourceNode = m_graph.GetNode(sourceNode);
        if (pSourceNode->GetType() == FluxGraphNodeType::Evaluate &&
            sourcePin == 0 &&
            HasFluxResultPin(FluxGraphNodeType::Evaluate, pSourceNode->GetCallable().FindMethodMeta()) &&
            !context.materialized.contains(key) &&
            GetUseCount(context, key) <= 1
        ) {
            context.evaluationStack.emplace_back(key);
            const bool compiled = CompileCall(context, sourceNode, GetCallObjectPin(FluxGraphNodeType::Evaluate));
            context.evaluationStack.pop_back();
            if (!compiled) {
                return {};
            }
            FluxValueRef result;
            result.sourceNode = sourceNode;
            result.sourcePin = sourcePin;
            result.operand = context.ToOperand(0);
            result.loopDepth = context.loopDepth;
            return result;
        }

        const FluxValueRef condition = EvaluateOutput(context, sourceNode, sourcePin);
        if (context.hasErrors) {
            return {};
        }

        if (condition.operand != context.ToOperand(0)) {
            EmitBinary(context, FluxOpcode::Copy, condition.operand, context.ToOperand(0), nodeId);
        }

        return condition;
    }

    void FluxGraphCompiler::ReleaseValue(FluxGraphCompileContext& context, const FluxValueRef& value) const {
        if (!value.IsValid() || !value.isRegister) {
            return;
        }

        /// значение, вычисленное снаружи цикла, не может быть освобождено внутри тела: тело
        /// исполняется многократно, а значение больше не пересчитывается
        if (value.loopDepth < context.loopDepth) {
            context.deferredReleases.emplace_back(value);
            return;
        }

        const uint64_t key = MakeFluxValueKey(value.sourceNode, value.sourcePin);

        auto&& pIt = context.pendingUses.find(key);
        if (pIt == context.pendingUses.end()) {
            return;
        }

        if (pIt->second > 0) {
            --pIt->second;
        }

        if (pIt->second == 0) {
            context.FreeRegister(value.registerIndex);
            context.pendingUses.erase(key);
            context.materialized.erase(key);

            /// ссылка на свойство больше не нужна - объект можно отпустить
            if (auto&& pOwnerIt = context.propertyOwners.find(key); pOwnerIt != context.propertyOwners.end()) {
                const FluxValueRef owner = pOwnerIt->second;
                context.propertyOwners.erase(pOwnerIt);
                ReleaseValue(context, owner);
            }
        }
    }

    bool FluxGraphCompiler::IsConstantBacked(const FluxGraphCompileContext& context, const FluxValueRef& value) const {
        if (value.operand < context.program->constants.size()) {
            return true;
        }
        if (!value.isRegister) {
            return false;
        }
        auto&& pOwnerIt = context.propertyOwners.find(MakeFluxValueKey(value.sourceNode, value.sourcePin));
        if (pOwnerIt == context.propertyOwners.end()) {
            return false;
        }
        return IsConstantBacked(context, pOwnerIt->second);
    }

    void FluxGraphCompiler::PushLoopScope(FluxGraphCompileContext& context) const {
        context.loopScopeStarts.emplace_back(static_cast<uint32_t>(context.deferredReleases.size()));
        ++context.loopDepth;
    }

    void FluxGraphCompiler::PopLoopScope(FluxGraphCompileContext& context) const {
        if (context.loopScopeStarts.empty()) {
            SRHalt("FluxGraphCompiler::PopLoopScope() : no loop scope to pop!");
            return;
        }

        const uint32_t start = context.loopScopeStarts.back();
        context.loopScopeStarts.pop_back();
        --context.loopDepth;

        Vector<FluxValueRef> pending;
        pending.reserve(context.deferredReleases.size() - start);
        for (uint32_t i = start; i < context.deferredReleases.size(); ++i) {
            pending.emplace_back(context.deferredReleases[i]);
        }
        context.deferredReleases.resize(start);

        /// накопленные освобождения применяются на уровне, где значения были материализованы.
        /// Если это всё ещё внутренний цикл, то они будут отложены снова
        for (auto&& value : pending) {
            ReleaseValue(context, value);
        }
    }

    /// ================================================== Генерация ===================================================

    FluxInstruction& FluxGraphCompiler::EmitInstruction(FluxGraphCompileContext& context, const FluxOpcode opcode, const uint32_t debugId) const {
        auto&& instruction = context.program->instructions.emplace_back();
        instruction.opcode = opcode;
        instruction.debugId = debugId;
        instruction.debugGraph = context.debugGraph;
        instruction.operands = Vector<FluxRegisterId>(context.program->allocator.Get());
        return instruction;
    }

    void FluxGraphCompiler::EmitBinary(FluxGraphCompileContext& context, const FluxOpcode opcode, const FluxRegisterId source, const FluxRegisterId destination, const uint32_t debugId) const {
        auto&& instruction = EmitInstruction(context, opcode, debugId);
        instruction.operands.reserve(2);
        instruction.operands.emplace_back(source);
        instruction.operands.emplace_back(destination);
    }

    void FluxGraphCompiler::EmitJump(FluxGraphCompileContext& context, const FluxOpcode opcode, const uint32_t labelIndex, const uint32_t debugId) const {
        auto&& instruction = EmitInstruction(context, opcode, debugId);
        instruction.operands.reserve(1);
        instruction.operands.emplace_back(static_cast<FluxRegisterId>(labelIndex));
    }

    uint32_t FluxGraphCompiler::CreateLabel(FluxGraphCompileContext& context, const StringView prefix) const {
        auto&& program = *context.program;

        FluxLabel& label = program.labels.emplace_back();
        label.name = String(program.allocator.Get());
        FormatTo(label.name, "{}_{}", prefix, context.labelCounter++);
        /// точка перехода станет известна позже - метка привязывается через BindLabel
        label.instructionPointer = 0;

        return static_cast<uint32_t>(program.labels.size() - 1);
    }

    void FluxGraphCompiler::BindLabel(FluxGraphCompileContext& context, const uint32_t labelIndex) const {
        auto&& program = *context.program;
        if (labelIndex >= program.labels.size()) {
            SRHalt("FluxGraphCompiler::BindLabel() : invalid label index!");
            return;
        }
        program.labels[labelIndex].instructionPointer = static_cast<uint32_t>(program.instructions.size());
    }

    void FluxGraphCompiler::BindLabelFolded(FluxGraphCompileContext& context, const uint32_t labelIndex) const {
        auto&& instructions = context.program->instructions;

        /// переход на метку, которая связывается прямо здесь, ничего не делает: код шага просто
        /// продолжается кодом следующего шага. Остальные переходы на эту метку не страдают -
        /// она встанет ровно туда, куда вёл убранный переход
        if (!instructions.empty()) {
            auto&& last = instructions.back();
            if (last.opcode == FluxOpcode::Jump && !last.operands.empty() && last.operands[0] == labelIndex) {
                instructions.pop_back();
            }
        }

        BindLabel(context, labelIndex);
    }

    /// ==================================================== Связи =====================================================

    uint32_t FluxGraphCompiler::GetFlowTarget(const uint32_t nodeId, const uint32_t pinIndex) const {
        auto&& pLink = m_graph.FindOutputLink(nodeId, pinIndex);
        return pLink ? pLink->GetTargetNode() : FluxInvalidNode;
    }

    uint32_t FluxGraphCompiler::GetUseCount(const FluxGraphCompileContext& context, const uint64_t key) {
        auto&& pIt = context.dataUseCount.find(key);
        return pIt == context.dataUseCount.end() ? 0 : pIt->second;
    }

    uint32_t FluxGraphCompiler::GetFlowInputCount(const FluxGraphCompileContext& context, const uint32_t nodeId) {
        auto&& pIt = context.flowInputCount.find(nodeId);
        return pIt == context.flowInputCount.end() ? 0 : pIt->second;
    }

    Optional<FluxProgram> FluxGraphCompiler::Compile() const {
        SR_TRACY_ZONE;

        if (m_graph.GetDomain() != FluxGraphDomain::Logic) {
            SR_ERROR("FluxGraph::Compile() : graph of {} domain is compiled by its own backend!", EnumReflector::ToStringAtom(m_graph.GetDomain()));
            return Optional<FluxProgram>();
        }

        if (Vector<String> errors; !m_graph.ValidateDomain(&errors)) {
            for (auto&& error : errors) {
                SR_ERROR("FluxGraph::Compile() : {}!", error);
            }
            return Optional<FluxProgram>();
        }

        FluxProgram program;
        program.allocator = (IAllocator*)(new MonotonicAllocator(64_KB));

        program.constants = Vector<FluxVariable>(program.allocator.Get());
        program.storage   = Vector<FluxVariable>(program.allocator.Get());
        program.instructions = Vector<FluxInstruction>(program.allocator.Get());
        program.labels = Vector<FluxLabel>(program.allocator.Get());

        program.constants.reserve(16);
        program.storage.reserve(16);
        program.instructions.reserve(m_graph.GetNodes().size() * 4);
        program.labels.reserve(16);

        Map<StringAtom, uint32_t> functionLabels;

        FluxGraphCompileContext context;
        context.program = &program;
        context.pRoot = &m_graph;
        context.pFunctionLabels = &functionLabels;

        /// константы и хранилище должны быть собраны до генерации инструкций: идентификатор операнда
        /// является смещением в общем адресном пространстве [constants][storage][registers]
        m_graph.CollectStorage(context);
        m_graph.CollectConstants(context);
        m_graph.CollectUsages(context);

        auto&& functions = m_graph.GetFunctions();
        Vector<FluxGraphCompileContext> functionContexts;
        functionContexts.reserve(functions.size());

        for (auto&& function : functions) {
            auto&& functionContext = functionContexts.emplace_back();
            functionContext.program = &program;
            functionContext.pRoot = &m_graph;
            functionContext.pFunction = &function;
            functionContext.debugGraph = static_cast<uint32_t>(functionContexts.size());
            functionContext.pFunctionLabels = &functionLabels;
            functionContext.storageIndices = context.storageIndices;

            function.GetGraph()->CollectConstants(functionContext);
            function.GetGraph()->CollectUsages(functionContext);
            context.hasErrors |= functionContext.hasErrors;
        }

        context.registerBase = static_cast<uint32_t>(program.constants.size() + program.storage.size());
        for (auto&& functionContext : functionContexts) {
            functionContext.registerBase = context.registerBase;
        }

        for (auto&& node : m_graph.GetNodes()) {
            if (context.hasErrors) {
                break;
            }
            if (node.GetType() != FluxGraphNodeType::Event) {
                continue;
            }
            context.ResetExecutionState();
            context.nodeId = node.GetId();
            CompileEventNode(context);
        }

        uint32_t labelCounter = context.labelCounter;
        uint32_t requiredRegisters = context.requiredRegisters;

        for (auto&& functionContext : functionContexts) {
            if (context.hasErrors) {
                break;
            }
            /// имена служебных меток должны оставаться уникальными в пределах программы
            functionContext.labelCounter = labelCounter;
            FluxGraphCompiler(*functionContext.pFunction->GetGraph()).CompileFunctionBody(functionContext);
            labelCounter = functionContext.labelCounter;
            requiredRegisters = SR_MAX(requiredRegisters, functionContext.requiredRegisters);
            context.hasErrors |= functionContext.hasErrors;
        }

        if (context.hasErrors) {
            SR_ERROR("FluxGraph::Compile() : failed to compile graph!");
            return Optional<FluxProgram>();
        }

        program.requiredRegisters = requiredRegisters;

        OptimizeProgram(program);

        return program;
    }
}