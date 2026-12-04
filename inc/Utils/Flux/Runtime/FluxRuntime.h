//
// Created by Monika on 08.08.2026.
//

#ifndef SR_ENGINE_COMMON_FLUX_RUNTIME_H
#define SR_ENGINE_COMMON_FLUX_RUNTIME_H

#include <Utils/Flux/Runtime/FluxExecution.h>
#include <Utils/Input/InputSystem.h>
#include <Utils/Reflection/ValuePool.h>

namespace SR_FLUX_NS {
    enum class RegisterType : uint8_t {
        Invalid,
        Constant,
        Storage,
        Register,
    };

    enum class RegisterOperation : uint8_t {
        Read,
        Write,
    };

    class SR_COMMON_DLL_API FluxRuntime final : public SR_HTYPES_NS::RefObject<FluxRuntime> {
        using Super = SR_HTYPES_NS::RefObject<FluxRuntime>;
        using OnInstructionExecutedCallback = SR_HTYPES_NS::Function<void(const FluxExecution&, const FluxInstruction&)>;
    public:
        FluxRuntime();
        explicit FluxRuntime(const FluxProgram* pProgram);
        ~FluxRuntime();

        void Emit(StringView labelName, const Vector<Reflection::Value>& args, UpdateMode updateMode, bool ignoreExisting = true);
        void Update(float_t dt, UpdateMode updateMode);
        /// Исполняет событие в этом же вызове до завершения всех его исполнений, включая порождённые fork,
        /// без тикового бюджета. Исполнения, запущенные через Emit, не продвигаются
        /// @return false - события нет, ошибка исполнения, превышен m_maxRunInstructions или рантайм уже исполняется
        bool RunToCompletion(StringView labelName, const Vector<Reflection::Value>& args);
        void SetStorage(uint32_t index, const Reflection::Value& value);
        bool Initialize();

        /// Объект, от имени которого исполняется программа (FluxUtils::GetActiveFluxComponent)
        void SetOwner(SRClass* pOwner) noexcept { m_pOwner = pOwner; }
        SR_NODISCARD SRClass* GetOwner() const noexcept { return m_pOwner; }
        /// Рантайм, исполняющий программу в этом потоке; nullptr вне Update и RunToCompletion
        SR_NODISCARD static FluxRuntime* GetCurrent() noexcept;

        SR_NODISCARD bool IsEmitted(StringView labelName) const;

        void SetOnInstructionExecutedCallback(OnInstructionExecutedCallback callback) { m_onInstructionExecutedCallback = std::move(callback); }

        const Vector<Reflection::Value>& GetConstants() { return m_constants; }
        const Vector<Reflection::Value>& GetStorage() { return m_storage; }

        void SetStorage(const Vector<Reflection::Value>& storage) { m_storage = storage; }
        void SetConstants(const Vector<Reflection::Value>& constants) { m_constants = constants; }

    private:
        SR_NODISCARD bool CreateExecution(StringView labelName, const Vector<Reflection::Value>& args, UpdateMode updateMode, bool ignoreExisting);
        uint32_t Execute(FluxExecution& execution, uint32_t budget);
        bool ExecuteInstruction(FluxExecution& execution, const FluxInstruction& instruction);
        bool ValidateInstruction(FluxExecution& execution, const FluxInstruction& instruction) const;
        bool CallMethod(FluxExecution& execution, const FluxInstruction& instruction);
        bool GetProperty(FluxExecution& execution, const FluxInstruction& instruction);
        bool SetProperty(FluxExecution& execution, const FluxInstruction& instruction);
        SR_NODISCARD const Reflection::Property* FindProperty(FluxExecution& execution, const FluxInstruction& instruction, SRClass*& pOwner);
        bool ForkExecution(FluxExecution& execution, const FluxInstruction& instruction);
        /// исполнения, порождённые fork, добавляются только между шагами планировщика: список
        /// исполнений нельзя трогать, пока по нему идёт цикл
        void FlushPendingExecutions();
        SR_NODISCARD RegisterType GetRegisterType(FluxExecution& execution, FluxRegisterId registerId) const;
        SR_NODISCARD Reflection::Value& GetRegister(FluxExecution& execution, FluxRegisterId registerId, RegisterType type, RegisterOperation operation);
        SR_NODISCARD Reflection::Value& GetResultRegister(FluxExecution& execution);
        SR_NODISCARD Reflection::Value LoadFluxVariable(const FluxVariable& variable);

    public:
        struct Accumulator {
            InputAccumulator input;
            float_t time = 0.0f;
        };

        uint32_t m_maxRegisters = 16;
        uint32_t m_maxExecutions = 256;
        uint32_t m_budgetPerTick = 1024;
        /// защита RunToCompletion от бесконечного цикла в графе
        uint32_t m_maxRunInstructions = 1000000;
        uint32_t m_maxCallDepth = 256;
        float_t m_tickDuration = 0.016f; // 1 / 60 FPS

        Accumulator m_accumulator;
        Accumulator m_fixedAccumulator;

        Vector<FluxExecution> m_executions;
        Vector<FluxExecution> m_pendingExecutions;
        Vector<FluxExecution> m_poolExecutions;
        Vector<void*> m_callArguments;
        Vector<Reflection::Value*> m_callValues;
        Vector<Reflection::ValuePool*> m_callResultPools;
        Vector<const Reflection::Method*> m_callMethods;

        OnInstructionExecutedCallback m_onInstructionExecutedCallback;

        bool m_initialized = false;
        bool m_validation = false;
        bool m_continueOnError = false;
        bool m_hasErrors = false;
        /// исполнение держит ссылку в m_executions: вложенный запуск того же рантайма из вызванного
        /// метода её инвалидирует, поэтому RunToCompletion и Update отклоняются, а Emit откладывается
        bool m_isExecuting = false;

        const FluxProgram* m_program = nullptr;
        SRClass* m_pOwner = nullptr;

        Vector<Reflection::Value> m_constants;
        Vector<Reflection::Value> m_storage;

    };
}

#endif //SR_ENGINE_COMMON_FLUX_RUNTIME_H
