//
// Created by Monika on 30.11.2026.
//

#ifndef SR_ENGINE_UTILS_DATA_ASSET_H
#define SR_ENGINE_UTILS_DATA_ASSET_H

#include <Utils/Resources/Asset.h>

namespace SR_UTILS_NS {
    /// Содержимое DataAsset. Может храниться и внутри владельца без файла (AssetSlot),
    /// поэтому отделено от IResource.
    /// @abstract
    class SR_COMMON_DLL_API AssetData : public Serializable, public SR_HTYPES_NS::SharedPtr<AssetData> {
        SR_CLASS()
        using Super = Serializable;
    public:
        using Ptr = SR_HTYPES_NS::SharedPtr<AssetData>;

    public:
        AssetData()
            : Serializable()
            , SR_HTYPES_NS::SharedPtr<AssetData>(this, SR_UTILS_NS::SharedPtrPolicy::Automatic)
        { }

        ~AssetData() override = default;

    };

    /// @abstract
    class SR_COMMON_DLL_API DataAsset : public Asset {
        SR_CLASS()
        using Super = Asset;
    public:
        using Ptr = SR_HTYPES_NS::SharedPtr<DataAsset>;

    public:
        SR_NODISCARD const AssetData::Ptr& GetData() const noexcept { return m_data; }
        void SetData(const AssetData::Ptr& pData) noexcept { m_data = pData; }

    private:
        /// @property
        AssetData::Ptr m_data;

    };
}

#endif //SR_ENGINE_UTILS_DATA_ASSET_H
