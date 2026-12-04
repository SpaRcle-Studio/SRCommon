//
// Created by Monika on 04.12.2026.
//

#ifndef SR_ENGINE_COMMON_FLUX_NATIVE_NODE_H
#define SR_ENGINE_COMMON_FLUX_NATIVE_NODE_H

#include <Utils/Serialization/Serializable.h>
#include <Utils/Common/Enumerations.h>
#include <Utils/Types/Ref.h>
#include <Utils/Types/RefObject.h>

namespace SR_UTILS_NS::Reflection {
    struct TypeInfo;
}

namespace SR_FLUX_NS {
    class FluxGraph;

    /// Домен графа определяет допустимые узлы и бэкенд исполнения: Logic - IR и FluxRuntime,
    /// Animation - анимационный бэкенд (без потока исполнения, вызовов методов и свойств объектов сцены)
    SR_ENUM_NS_CLASS_T(FluxGraphDomain, uint8_t,
        Logic,
        Animation
    );

    /// Тип пина позы. Значений не имеет: позы живут в экземпляре анимационного бэкенда, пин задаёт только связь
    /// @dontScript
    class SR_COMMON_DLL_API FluxPose : public SRClass {
        SR_CLASS()
    };

    struct FluxNativePin {
        StringAtom name;
        const Reflection::TypeInfo* pTypeInfo = nullptr;
        bool isFlow = false;
    };

    /// Узел графа с логикой на C++: пины задаёт класс, настройки - его свойства. Создаётся фабрикой
    /// по имени класса, исполняется бэкендом домена, который этот узел поддерживает.
    /// @abstract
    class SR_COMMON_DLL_API FluxNativeNode : public Serializable, public SR_HTYPES_NS::RefObject<FluxNativeNode> {
        SR_CLASS()
        using Super = Serializable;
    public:
        using Ptr = SR_HTYPES_NS::Ref<FluxNativeNode>;

    public:
        ~FluxNativeNode() override = default;

    public:
        SR_NODISCARD virtual StringAtom GetTitle() const;
        SR_NODISCARD virtual bool SupportsDomain(FluxGraphDomain domain) const { return false; }
        /// Порядок пинов - их индексы в связях графа
        virtual void GetPins(Vector<FluxNativePin>& inputs, Vector<FluxNativePin>& outputs) const { }

        SR_NODISCARD FluxGraph* GetGraph() const noexcept { return m_pGraph; }
        void SetGraph(FluxGraph* pGraph) noexcept { m_pGraph = pGraph; }
        /// Структура узла изменилась в обход графа: граф поднимает ревизию
        void MarkGraphDirty() const;

        SR_NODISCARD static const Reflection::TypeInfo* GetPoseType();
        SR_NODISCARD static Ptr Clone(const FluxNativeNode& node);

    private:
        FluxGraph* m_pGraph = nullptr;

    };
}

#endif //SR_ENGINE_COMMON_FLUX_NATIVE_NODE_H
