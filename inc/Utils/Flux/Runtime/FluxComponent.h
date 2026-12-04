//
// Created by Monika on 22.08.2026.
//

#ifndef SR_ENGINE_COMMON_FLUX_COMPONENT_H
#define SR_ENGINE_COMMON_FLUX_COMPONENT_H

#include <Utils/ECS/Component.h>
#include <Utils/Resources/AssetSlot.h>
#include <Utils/Flux/Graph/FluxGraphAsset.h>
#include <Utils/Flux/Runtime/FluxExecution.h>

namespace SR_FLUX_NS {
    struct FluxProgram;
    class FluxRuntime;

    /// @category(Scripting) @displayName(Flux)
    class SR_COMMON_DLL_API FluxComponent : public Component {
        using Super = Component;
        SR_CLASS()
    public:
        using Ptr = SR_HTYPES_NS::Ref<FluxComponent>;

    public:
        FluxComponent();

    public:
        void Update(float_t dt) override;
        void FixedUpdate() override;

        SR_NODISCARD Path GetGraphPath() const;
        SR_NODISCARD FluxGraph* GetGraph() const;
        SR_NODISCARD const AssetSlot& GetGraphSlot() const noexcept { return m_graph; }
        SR_NODISCARD bool HasGraph() const noexcept { return m_graph.GetMode() != AssetSlotMode::None; }
        SR_NODISCARD const SR_HTYPES_NS::Ref<FluxRuntime>& GetRuntime() const;

    private:
        /// @method @editorButton @condition(This.HasGraph())
        void InspectGraph();
        /// @method @evaluate @dontPack
        const Reflection::Value& GetVariable(StringAtom name) const;

        void DoUpdate(float_t dt, UpdateMode updateMode);
        void InitializeRuntime();

    private:
        /// @property @dontScript
        AssetSlot m_graph;
        /// @property @dontScript
        Map<StringAtom, Reflection::Value> m_variables;

    private:
        Vector<Reflection::Value> m_callArguments;
        SR_HTYPES_NS::Ref<FluxRuntime> m_runtime;
        uint64_t m_runtimeRevision = 0;
        uint64_t m_programRevision = 0;

    };
}

#endif //SR_ENGINE_COMMON_FLUX_COMPONENT_H
