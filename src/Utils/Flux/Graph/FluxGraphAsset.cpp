//
// Created by Monika on 21.08.2026.
//

#include <Utils/Flux/Graph/FluxGraphAsset.h>

#include <Codegen/FluxGraphAsset.generated.hpp>

namespace SR_FLUX_NS {
    void FluxGraphAsset::OnAssetLoaded() {
        Super::OnAssetLoaded();

        if (!GetGraph()) {
            SetData(AssetData::Ptr(new FluxGraph()));
        }
    }

    FluxGraph* FluxGraphAsset::GetGraph() const {
        return dynamic_cast<FluxGraph*>(const_cast<AssetData*>(GetData().Get()));
    }
}
