//
// Created by Monika on 30.11.2026.
//

#ifndef SR_ENGINE_UTILS_ASSET_SLOT_H
#define SR_ENGINE_UTILS_ASSET_SLOT_H

#include <Utils/Resources/DataAsset.h>
#include <Utils/Common/Enumerations.h>

namespace SR_UTILS_NS {
    SR_ENUM_NS_CLASS_T(AssetSlotMode, uint8_t,
        None, File, Embedded
    )

    /// Данные DataAsset, взятые либо из файла (общие для всех владельцев), либо встроенные во владельца.
    /// Тип ассета и данных задаёт владелец в инициализаторе поля, в файл они не пишутся.
    /// Перезагрузку файла и смену источника владелец отслеживает по GetRevision().
    /// @inspector(AssetSlotPropertyDrawer)
    class SR_COMMON_DLL_API AssetSlot : public Serializable {
        SR_CLASS()
        using Super = Serializable;
    public:
        AssetSlot() = default;
        AssetSlot(StringAtom assetType, StringAtom dataType);
        AssetSlot(const AssetSlot& other);
        AssetSlot(AssetSlot&& other) noexcept;
        AssetSlot& operator=(const AssetSlot& other);
        AssetSlot& operator=(AssetSlot&& other) noexcept;
        ~AssetSlot() override;

    public:
        void OnPostLoad() override;
        void CloneTo(SRClass& clone) const override;

        SR_NODISCARD SRClass* GetPropertiesObject() const override;

        void Reset();
        bool SetFile(const Path& path);
        void SetEmbedded(const AssetData::Ptr& pData);

        /// Копия данных файла становится встроенной; без файла создаются данные по умолчанию.
        bool MakeEmbedded();
        /// Текущие данные сохраняются в файл (существующий перезаписывается), слот переключается на него.
        bool ExportToFile(const Path& path);
        bool SaveFile() const;

        SR_NODISCARD AssetSlotMode GetMode() const noexcept { return m_mode; }
        SR_NODISCARD const Path& GetPath() const noexcept { return m_path; }
        SR_NODISCARD StringAtom GetAssetType() const noexcept { return m_assetType; }
        SR_NODISCARD StringAtom GetDataType() const noexcept { return m_dataType; }
        SR_NODISCARD uint64_t GetRevision() const noexcept;

        SR_NODISCARD const DataAsset::Ptr& GetAsset() const;
        SR_NODISCARD AssetData* GetDataBase() const;

        template<class T> SR_NODISCARD T* GetData() const {
            return dynamic_cast<T*>(GetDataBase());
        }

    private:
        void LoadAsset() const;
        void ReleaseAsset() const;
        void CopyFrom(const AssetSlot& other);

        SR_NODISCARD AssetData::Ptr CreateDefaultData() const;
        SR_NODISCARD static AssetData::Ptr CloneData(const AssetData& data);

    private:
        /// @property @hidden
        AssetSlotMode m_mode = AssetSlotMode::None;
        /// @property @hidden
        Path m_path;
        /// @property @hidden
        AssetData::Ptr m_embedded;
        /// @property @hidden @dontSave
        StringAtom m_assetType;
        /// @property @hidden @dontSave
        StringAtom m_dataType;

        mutable DataAsset::Ptr m_pAsset;
        mutable bool m_isLoadFailed = false;
        uint64_t m_revision = 0;

    };
}

#endif //SR_ENGINE_UTILS_ASSET_SLOT_H
