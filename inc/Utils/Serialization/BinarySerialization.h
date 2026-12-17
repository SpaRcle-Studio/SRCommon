//
// Created by Monika on 03.12.2026.
//

#ifndef SR_ENGINE_UTILS_BINARY_SERIALIZATION_H
#define SR_ENGINE_UTILS_BINARY_SERIALIZATION_H

#include <Utils/Serialization/BaseSerialization.h>

namespace SR_UTILS_NS {
    /// Компактное двоичное представление того же дерева узлов, что у SRA и JSON: любой Serializable пишется в него
    /// без изменений. Разбор не доверяет входным данным (сеть): ошибка в данных - false, а не падение
    class SR_COMMON_DLL_API BinaryISerialization : public IBaseSerialization {
    public:
        /// Двоичные данные, а не текст: для SaveToFile и кода, который работает со строкой
        SR_NODISCARD String ToStringBase() const noexcept override;

        void ToBytes(Vector<uint8_t>& bytes) const;

    protected:
        struct Reader {
            const uint8_t* pData = nullptr;
            SizeType size = 0;
            SizeType offset = 0;
        };

    protected:
        static void EncodeNode(Vector<uint8_t>& bytes, const SerializationNode& node);
        SR_NODISCARD bool DecodeNode(Reader& reader, SerializationNode& node, uint32_t depth);

        static void WriteVarUInt(Vector<uint8_t>& bytes, uint64_t value);
        static void WriteRaw(Vector<uint8_t>& bytes, const void* pData, SizeType size);
        SR_NODISCARD static bool ReadVarUInt(Reader& reader, uint64_t& value);
        SR_NODISCARD static bool ReadRaw(Reader& reader, void* pData, SizeType size);

    };

    class SR_COMMON_DLL_API BinarySerializer : public IBaseSerializer, public BinaryISerialization {
    public:
        BinarySerializer();

        /// Очищает записанное, сохраняя память пулов для следующей записи
        void Reset();

    public:
        SR_NODISCARD SR_UTILS_NS::RawPointerHolder<IDeserializer> CreateDeserializer() const override;

    private:
        SR_NODISCARD bool IsAllowEmptyElementsInArrayImpl() const noexcept override { return IsAllowEmptyElementsInArray(); }

    };

    class SR_COMMON_DLL_API BinaryDeserializer : public IBaseDeserializer, public BinaryISerialization {
        friend BinarySerializer;
    public:
        SR_NODISCARD bool LoadFromFile(const SR_UTILS_NS::Path& path) override;
        SR_NODISCARD bool LoadFromString(const String& str) override;
        /// Ошибку не логирует: испорченные данные из сети - обычная ситуация, решает вызывающий
        SR_NODISCARD bool LoadFromBytes(const uint8_t* pData, SizeType size);

        SR_NODISCARD bool ShouldSetDefaults(const SerializationId& /* name */) const noexcept override { return true; }
        SR_NODISCARD bool ShouldSetDefaults() const noexcept override { return true; }
        SR_NODISCARD bool AllowNewMapKeys() const noexcept override { return false; }
        SR_NODISCARD bool IsPreserveMode() const noexcept override { return false; }
        SR_NODISCARD bool AllowReAllocPointer(ReAllocPointerReason /* reason */) const noexcept override { return false; }

        void ReportError(const String& message) override;

    };
}

#endif //SR_ENGINE_UTILS_BINARY_SERIALIZATION_H
