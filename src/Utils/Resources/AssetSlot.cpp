//
// Created by Monika on 30.11.2026.
//

#include <Utils/Resources/AssetSlot.h>
#include <Utils/FileSystem/PathDataAccessor.h>

#include <Codegen/AssetSlot.generated.hpp>

namespace SR_UTILS_NS {
    AssetSlot::AssetSlot(StringAtom assetType, StringAtom dataType)
        : Super()
        , m_assetType(assetType)
        , m_dataType(dataType)
    { }

    AssetSlot::AssetSlot(const AssetSlot& other)
        : Super(other)
    {
        CopyFrom(other);
    }

    AssetSlot::AssetSlot(AssetSlot&& other) noexcept
        : Super(other)
        , m_mode(SR_EXCHANGE(other.m_mode, AssetSlotMode::None))
        , m_path(std::move(other.m_path))
        , m_embedded(SR_EXCHANGE(other.m_embedded, {}))
        , m_assetType(other.m_assetType)
        , m_dataType(other.m_dataType)
        , m_pAsset(SR_EXCHANGE(other.m_pAsset, {}))
        , m_isLoadFailed(other.m_isLoadFailed)
        , m_revision(other.m_revision)
    { }

    AssetSlot& AssetSlot::operator=(const AssetSlot& other) {
        if (this != &other) {
            CopyFrom(other);
        }
        return *this;
    }

    AssetSlot& AssetSlot::operator=(AssetSlot&& other) noexcept {
        if (this != &other) {
            ReleaseAsset();
            m_mode = SR_EXCHANGE(other.m_mode, AssetSlotMode::None);
            m_path = std::move(other.m_path);
            m_embedded = SR_EXCHANGE(other.m_embedded, {});
            m_assetType = other.m_assetType;
            m_dataType = other.m_dataType;
            m_pAsset = SR_EXCHANGE(other.m_pAsset, {});
            m_isLoadFailed = other.m_isLoadFailed;
            ++m_revision;
        }
        return *this;
    }

    AssetSlot::~AssetSlot() {
        ReleaseAsset();
    }

    void AssetSlot::CopyFrom(const AssetSlot& other) {
        ReleaseAsset();

        m_mode = other.m_mode;
        m_path = other.m_path;
        m_assetType = other.m_assetType;
        m_dataType = other.m_dataType;
        m_isLoadFailed = other.m_isLoadFailed;

        /// Встроенные данные принадлежат владельцу: копия слота не должна менять оригинал.
        m_embedded = other.m_embedded ? CloneData(*other.m_embedded) : AssetData::Ptr();

        if (other.m_pAsset) {
            m_pAsset = other.m_pAsset;
            m_pAsset->AddUsePoint();
        }

        ++m_revision;
    }

    void AssetSlot::OnPostLoad() {
        Super::OnPostLoad();
        ReleaseAsset();
        m_isLoadFailed = false;
        ++m_revision;
    }

    void AssetSlot::CloneTo(SRClass& clone) const {
        SR_TRACY_ZONE;
        Super::CloneTo(clone);
        static_cast<AssetSlot&>(clone).CopyFrom(*this);
    }

    SRClass* AssetSlot::GetPropertiesObject() const {
        if (m_mode == AssetSlotMode::Embedded && m_embedded) {
            return const_cast<AssetData*>(m_embedded.Get());
        }
        return Super::GetPropertiesObject();
    }

    void AssetSlot::Reset() {
        ReleaseAsset();
        m_mode = AssetSlotMode::None;
        m_path = Path();
        m_embedded.Reset();
        m_isLoadFailed = false;
        ++m_revision;
    }

    bool AssetSlot::SetFile(const Path& path) {
        SR_TRACY_ZONE;

        ReleaseAsset();
        m_embedded.Reset();
        m_path = path;
        m_mode = path.IsEmpty() ? AssetSlotMode::None : AssetSlotMode::File;
        m_isLoadFailed = false;
        ++m_revision;

        if (m_mode == AssetSlotMode::None) {
            return true;
        }

        LoadAsset();
        return m_pAsset.Valid();
    }

    void AssetSlot::SetEmbedded(const AssetData::Ptr& pData) {
        ReleaseAsset();
        m_path = Path();
        m_embedded = pData;
        m_mode = pData ? AssetSlotMode::Embedded : AssetSlotMode::None;
        m_isLoadFailed = false;
        ++m_revision;
    }

    bool AssetSlot::MakeEmbedded() {
        SR_TRACY_ZONE;

        if (m_mode == AssetSlotMode::Embedded && m_embedded) {
            return true;
        }

        AssetData::Ptr pData;

        if (auto&& pFileData = GetDataBase()) {
            pData = CloneData(*pFileData);
        }
        else {
            pData = CreateDefaultData();
        }

        if (!pData) {
            SR_ERROR("AssetSlot::MakeEmbedded() : failed to create data!\n\tData type: {}\n\tPath: {}", m_dataType, m_path);
            return false;
        }

        SetEmbedded(pData);
        return true;
    }

    bool AssetSlot::ExportToFile(const Path& rawPath) {
        SR_TRACY_ZONE;

        if (m_assetType.empty()) {
            SR_ERROR("AssetSlot::ExportToFile() : asset type is not set!\n\tPath: {}", rawPath);
            return false;
        }

        AssetData::Ptr pData;
        if (auto&& pCurrentData = GetDataBase()) {
            pData = CloneData(*pCurrentData);
        }
        else {
            pData = CreateDefaultData();
        }

        if (!pData) {
            SR_ERROR("AssetSlot::ExportToFile() : nothing to export!\n\tPath: {}", rawPath);
            return false;
        }

        auto&& path = rawPath.RemoveSubPath(ResourceManager::Instance().GetResPath());

        Asset::Ptr pAsset;
        if (CoreResLoader::GetResPath().Concat(path).IsFile()) {
            pAsset = Asset::Load<Asset>(path);
        }
        else {
            pAsset = Asset::CreateNew(path, m_assetType);
        }

        auto&& pDataAsset = DynamicPointerCast<DataAsset>(pAsset);
        if (!pDataAsset || !pDataAsset->GetMeta()->IsSameOrInherited(m_assetType)) {
            SR_ERROR("AssetSlot::ExportToFile() : file contains an asset of another type!\n\tExpected: {}\n\tPath: {}", m_assetType, path);
            return false;
        }

        pDataAsset->SetData(pData);

        if (!pDataAsset->SaveAsset(path)) {
            SR_ERROR("AssetSlot::ExportToFile() : failed to save asset!\n\tPath: {}", path);
            return false;
        }

        return SetFile(path);
    }

    bool AssetSlot::SaveFile() const {
        if (m_mode != AssetSlotMode::File) {
            return false;
        }

        auto&& pAsset = GetAsset();
        if (!pAsset) {
            SR_ERROR("AssetSlot::SaveFile() : asset is not loaded!\n\tPath: {}", m_path);
            return false;
        }

        return pAsset->SaveAsset();
    }

    uint64_t AssetSlot::GetRevision() const noexcept {
        const uint64_t reloadCount = m_pAsset ? m_pAsset->GetReloadCount() : 0;
        return (m_revision << 16U) | reloadCount;
    }

    const DataAsset::Ptr& AssetSlot::GetAsset() const {
        if (!m_pAsset && m_mode == AssetSlotMode::File && !m_isLoadFailed) {
            LoadAsset();
        }
        return m_pAsset;
    }

    AssetData* AssetSlot::GetDataBase() const {
        switch (m_mode) {
            case AssetSlotMode::Embedded:
                return const_cast<AssetData*>(m_embedded.Get());
            case AssetSlotMode::File:
                if (auto&& pAsset = GetAsset()) {
                    return const_cast<AssetData*>(pAsset->GetData().Get());
                }
                return nullptr;
            default:
                return nullptr;
        }
    }

    void AssetSlot::LoadAsset() const {
        SR_TRACY_ZONE;

        if (m_pAsset || m_path.IsEmpty()) {
            return;
        }

        auto&& pAsset = DynamicPointerCast<DataAsset>(Asset::Load<Asset>(m_path));
        if (!pAsset) {
            SR_ERROR("AssetSlot::LoadAsset() : failed to load data asset!\n\tPath: {}", m_path);
            m_isLoadFailed = true;
            return;
        }

        if (!m_assetType.empty() && !pAsset->GetMeta()->IsSameOrInherited(m_assetType)) {
            SR_ERROR("AssetSlot::LoadAsset() : asset has wrong type!\n\tExpected: {}\n\tActual: {}\n\tPath: {}",
                m_assetType, pAsset->GetMeta()->GetFactoryName(), m_path);
            m_isLoadFailed = true;
            return;
        }

        m_pAsset = pAsset;
        m_pAsset->AddUsePoint();
    }

    void AssetSlot::ReleaseAsset() const {
        if (m_pAsset) {
            m_pAsset->RemoveUsePoint();
            m_pAsset.Reset();
        }
    }

    AssetData::Ptr AssetSlot::CreateDefaultData() const {
        if (m_dataType.empty()) {
            return nullptr;
        }
        return Factory::Instance().Create<AssetData>(m_dataType);
    }

    AssetData::Ptr AssetSlot::CloneData(const AssetData& data) {
        auto&& pClone = Factory::Instance().Create<AssetData>(data.GetMeta()->GetFactoryName());
        if (!pClone) {
            SR_ERROR("AssetSlot::CloneData() : failed to create object of type \"{}\"!", data.GetMeta()->GetFactoryName());
            return nullptr;
        }
        data.CloneTo(*pClone);
        return pClone;
    }
}
