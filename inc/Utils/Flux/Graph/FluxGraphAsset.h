//
// Created by Monika on 21.08.2026.
//

#ifndef SR_ENGINE_COMMON_FLUX_GRAPH_ASSET_H
#define SR_ENGINE_COMMON_FLUX_GRAPH_ASSET_H

#include <Utils/Resources/DataAsset.h>
#include <Utils/Flux/Graph/FluxGraph.h>

namespace SR_FLUX_NS {
    /// @dontScript @extension(flux)
    class SR_COMMON_DLL_API FluxGraphAsset : public DataAsset {
        using Super = DataAsset;
        SR_CLASS()
    public:
        using Ptr = SR_HTYPES_NS::Ref<FluxGraphAsset>;

    public:
        void OnAssetLoaded() override;

        SR_NODISCARD FluxGraph* GetGraph() const;

    };
}

#endif //SR_ENGINE_COMMON_FLUX_GRAPH_ASSET_H
