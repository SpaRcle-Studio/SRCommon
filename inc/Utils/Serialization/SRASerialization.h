//
// Created by Monika on 17.10.2024.
//

#ifndef SR_COMMON_SERIALIZATION_SRA_SERIALIZATION_H
#define SR_COMMON_SERIALIZATION_SRA_SERIALIZATION_H

#include <Utils/Serialization/BaseSerialization.h>

namespace SR_UTILS_NS {
    /// SpaRcle Assert serialization / deserialization

    class SR_COMMON_DLL_API SRAISerialization : public IBaseSerialization {
    public:
        void SetUseTabs(const bool value) noexcept { m_isNeedUseTabs = value; }
        void SetUseNumericDepth(const bool value) noexcept { m_isNeedNumericDepth = value; }

        SR_NODISCARD bool IsNeedUseTabs() const noexcept;
        SR_NODISCARD bool IsNeedNumericDepth() const noexcept { return m_isNeedNumericDepth; }

        SR_NODISCARD String ToStringBase() const noexcept override;

    private:
        void SerializeNode(String& result, const SerializationNode& node, uint64_t depth) const;
        SR_NODISCARD StringView GenerateTabs(uint64_t depth) const;
        SR_NODISCARD static StringView StringFromSmallInt(uint64_t value);
        SR_NODISCARD uint64_t AnalyzeByteSize(const SerializationNode& node, uint64_t depth) const;

    private:
        bool m_isNeedUseTabs = false;
        bool m_isNeedNumericDepth = false;

    };

    class SRADeserializer;

    class SR_COMMON_DLL_API SRASerializer : public IBaseSerializer, public SRAISerialization {
    public:
        SRASerializer();

    public:
        SR_NODISCARD SR_UTILS_NS::RawPointerHolder<IDeserializer> CreateDeserializer() const override;

    private:
        SR_NODISCARD bool IsAllowEmptyElementsInArrayImpl() const noexcept override { return IsAllowEmptyElementsInArray(); }

    };

    class SR_COMMON_DLL_API SRADeserializer : public IBaseDeserializer, public SRAISerialization {
        friend SRASerializer;
    public:
        SR_NODISCARD bool LoadFromFile(const SR_UTILS_NS::Path& path) override;
        SR_NODISCARD bool LoadFromString(const String& str) override;
        SR_NODISCARD bool LoadFromNode(SR_UTILS_NS::SerializationNode&& node);

        SR_NODISCARD bool ShouldSetDefaults(const SerializationId& /* name */) const noexcept override { return true; }
        SR_NODISCARD bool ShouldSetDefaults() const noexcept override { return true; }
        SR_NODISCARD bool AllowNewMapKeys() const noexcept override { return false; }
        SR_NODISCARD bool IsPreserveMode() const noexcept override { return false; }
        SR_NODISCARD bool AllowReAllocPointer(ReAllocPointerReason /* reason */) const noexcept override { return false; }

        void ReportError(const String& message) override;

    private:
        SR_NODISCARD bool LoadFromStringsBuffer(const Vector<StringView>& lines);

    };
}

#endif //SR_COMMON_SERIALIZATION_SRA_SERIALIZATION_H
