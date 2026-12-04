//
// Created by Monika on 22.08.2026.
//

#include <Utils/Flux/Runtime/FluxComponent.h>
#include <Utils/Flux/Runtime/FluxRuntime.h>
#include <Utils/Common/SubscriptionMessage.h>
#include <Utils/Events/Broadcaster.h>
#include <Utils/Types/Time.h>

#include <Codegen/FluxComponent.generated.hpp>

namespace SR_FLUX_NS {
    FluxComponent::FluxComponent()
        : Super()
        , m_graph(FluxGraphAsset::GetClassStaticName(), FluxGraph::GetClassStaticName())
    { }

    void FluxComponent::InitializeRuntime() {
        /// ревизия берётся после GetData: первое обращение загружает файл, и в ревизию входит счётчик его перезагрузок
        auto&& pGraph = m_graph.GetData<FluxGraph>();
        const uint64_t revision = m_graph.GetRevision();
        /// программа графа пересобирается на месте, поэтому рантайм со старой программой исполнять нельзя
        auto&& pProgram = pGraph ? pGraph->GetProgram() : nullptr;
        const uint64_t programRevision = pGraph ? pGraph->GetProgramRevision() : 0;
        if (m_runtime && revision == m_runtimeRevision && programRevision == m_programRevision) {
            return;
        }

        SR_TRACY_ZONE;

        m_runtime.Reset();
        m_runtimeRevision = revision;
        m_programRevision = programRevision;

        if (!pProgram) {
            return;
        }

        m_runtime = new FluxRuntime(pProgram);
        m_runtime->SetOwner(this);
        m_runtime->Emit("Start", {}, UpdateMode::Any);
    }

    void FluxComponent::DoUpdate(float_t dt, UpdateMode updateMode) {
        SR_TRACY_ZONE;

        InitializeRuntime();

        const StringView eventName = updateMode == UpdateMode::FixedUpdate ? "FixedUpdate" : "Update";

        if (m_runtime) {
            if (!m_runtime->IsEmitted(eventName) && !m_runtime->IsEmitted("Start")) {
                if (updateMode == UpdateMode::Update) {
                    m_callArguments.resize(1);
                    m_callArguments[0] = Reflection::Value::Create(dt);
                }
                else {
                    m_callArguments.clear();
                }
                m_runtime->Emit(eventName, m_callArguments, updateMode);
            }
            m_runtime->Update(dt, updateMode);
        }
    }

    void FluxComponent::Update(float_t dt) {
        DoUpdate(dt, UpdateMode::Update);
        Super::Update(dt);
    }

    void FluxComponent::FixedUpdate() {
        DoUpdate(SR_HTYPES_NS::Time::Instance().FixedDeltaTime(), UpdateMode::FixedUpdate);
        Super::FixedUpdate();
    }

    void FluxComponent::InspectGraph() {
        SubscriptionMessage message;
        message.SetStringAtom("ClassName", FluxComponent::GetClassStaticName());
        message.SetInt("EntityId", GetEntityId());
        Broadcaster::Instance().Broadcast(Events::EVENT_DO_INSPECT_ENTITY_ID, message);
    }

    const SR_HTYPES_NS::Ref<FluxRuntime>& FluxComponent::GetRuntime() const {
        return m_runtime;
    }

    Path FluxComponent::GetGraphPath() const {
        return m_graph.GetMode() == AssetSlotMode::File ? m_graph.GetPath() : Path();
    }

    FluxGraph* FluxComponent::GetGraph() const {
        return m_graph.GetData<FluxGraph>();
    }

    const Reflection::Value& FluxComponent::GetVariable(StringAtom name) const {
        if (auto&& pIt = m_variables.find(name); pIt != m_variables.end()) {
            return pIt->second;
        }
        static Reflection::Value EMPTY_VALUE;
        return EMPTY_VALUE;
    }
}
