//
// Created by Monika on 04.12.2026.
//

#include <Utils/Flux/Graph/FluxNativeNode.h>
#include <Utils/Flux/Graph/FluxGraph.h>
#include <Utils/Reflection/ReflectedType.h>
#include <Utils/TypeTraits/Factory.h>
#include <Utils/TypeTraits/SRClassMeta.h>

#include <Codegen/FluxNativeNode.generated.hpp>

namespace SR_FLUX_NS {
    StringAtom FluxNativeNode::GetTitle() const {
        return GetMeta()->GetFactoryName();
    }

    void FluxNativeNode::MarkGraphDirty() const {
        if (m_pGraph) {
            m_pGraph->Invalidate();
        }
    }

    const Reflection::TypeInfo* FluxNativeNode::GetPoseType() {
        Reflection::TypeInfoKey key;
        key.kind = Reflection::TypeKind::Object;
        key.name = FluxPose::GetClassStaticName();
        return Reflection::ResolveTypeInfo(key);
    }

    FluxNativeNode::Ptr FluxNativeNode::Clone(const FluxNativeNode& node) {
        auto&& pClone = Factory::Instance().Create<FluxNativeNode>(node.GetMeta()->GetFactoryName());
        if (!pClone) {
            SR_ERROR("FluxNativeNode::Clone() : failed to create node of type \"{}\"!", node.GetMeta()->GetFactoryName());
            return nullptr;
        }
        node.CloneTo(*pClone);
        return pClone;
    }
}
