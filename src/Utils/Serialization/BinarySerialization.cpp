//
// Created by Monika on 03.12.2026.
//

#include <Utils/Serialization/BinarySerialization.h>
#include <Utils/FileSystem/FileSystem.h>

namespace SR_UTILS_NS {
    static constexpr std::array<uint8_t, 4> BINARY_SERIALIZATION_HEADER = { 'S', 'R', 'B', 1 };

    /// Вложенность реальных данных намного меньше, предел защищает стек от испорченного входа
    static constexpr uint32_t BINARY_SERIALIZATION_MAX_DEPTH = 256;

    String BinaryISerialization::ToStringBase() const noexcept {
        SR_TRACY_ZONE;

        Vector<uint8_t> bytes;
        ToBytes(bytes);

        return String(StringView(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
    }

    void BinaryISerialization::ToBytes(Vector<uint8_t>& bytes) const {
        SR_TRACY_ZONE;

        bytes.clear();
        WriteRaw(bytes, BINARY_SERIALIZATION_HEADER.data(), BINARY_SERIALIZATION_HEADER.size());
        EncodeNode(bytes, m_root);
    }

    void BinaryISerialization::EncodeNode(Vector<uint8_t>& bytes, const SerializationNode& node) {
        const auto type = static_cast<uint8_t>(node.type);
        WriteRaw(bytes, &type, sizeof(type));

        /// Имя, а не хеш: по размеру то же самое, а данные можно перевести обратно в текстовый формат
        const StringView name = node.id.GetNameView();
        WriteVarUInt(bytes, name.size());
        WriteRaw(bytes, name.data(), name.size());

        switch (node.type) {
            case SerializationDataType::Root:
            case SerializationDataType::Object:
            case SerializationDataType::Item:
            case SerializationDataType::Array:
                WriteVarUInt(bytes, node.children.size());
                for (auto&& child : node.children) {
                    EncodeNode(bytes, child);
                }
                break;
            case SerializationDataType::String:
                WriteVarUInt(bytes, node.string.size());
                WriteRaw(bytes, node.string.data(), node.string.size());
                break;
            case SerializationDataType::Boolean: {
                const uint8_t value = node.data.boolean ? 1 : 0;
                WriteRaw(bytes, &value, sizeof(value));
                break;
            }
            case SerializationDataType::Integer: {
                /// Zigzag: малые отрицательные числа тоже занимают мало байт
                const auto value = static_cast<uint64_t>(node.data.integer);
                WriteVarUInt(bytes, (value << 1) ^ static_cast<uint64_t>(node.data.integer >> 63));
                break;
            }
            case SerializationDataType::Floating: {
                uint32_t bits = 0;
                memcpy(&bits, &node.data.floating, sizeof(bits));
                for (uint32_t i = 0; i < sizeof(bits); ++i) {
                    bytes.emplace_back(static_cast<uint8_t>(bits >> (i * 8)));
                }
                break;
            }
            case SerializationDataType::Double: {
                uint64_t bits = 0;
                memcpy(&bits, &node.data.floatingDouble, sizeof(bits));
                for (uint32_t i = 0; i < sizeof(bits); ++i) {
                    bytes.emplace_back(static_cast<uint8_t>(bits >> (i * 8)));
                }
                break;
            }
            default:
                break;
        }
    }

    bool BinaryISerialization::DecodeNode(Reader& reader, SerializationNode& node, uint32_t depth) {
        if (depth > BINARY_SERIALIZATION_MAX_DEPTH) {
            return false;
        }

        uint8_t type = 0;
        if (!ReadRaw(reader, &type, sizeof(type)) || type > static_cast<uint8_t>(SerializationDataType::Null)) {
            return false;
        }

        node.type = static_cast<SerializationDataType>(type);

        uint64_t nameLength = 0;
        if (!ReadVarUInt(reader, nameLength) || nameLength >= SerializationId::GetMaxNameLength() || nameLength > reader.size - reader.offset) {
            return false;
        }

        node.id = SerializationId::CreateFromString(StringView(reinterpret_cast<const char*>(reader.pData + reader.offset), nameLength));
        reader.offset += nameLength;

        switch (node.type) {
            case SerializationDataType::Root:
            case SerializationDataType::Object:
            case SerializationDataType::Item:
            case SerializationDataType::Array: {
                uint64_t count = 0;
                /// Каждый узел занимает минимум два байта: так ложный огромный счетчик не выделит память
                if (!ReadVarUInt(reader, count) || count > (reader.size - reader.offset) / 2) {
                    return false;
                }

                node.children.reserve(count);

                for (uint64_t i = 0; i < count; ++i) {
                    if (!DecodeNode(reader, node.AddChild(GetNodesPool()), depth + 1)) {
                        return false;
                    }
                }
                return true;
            }
            case SerializationDataType::String: {
                uint64_t length = 0;
                if (!ReadVarUInt(reader, length) || length > reader.size - reader.offset) {
                    return false;
                }

                node.string = String(reinterpret_cast<const char*>(reader.pData + reader.offset), length, GetStringsPool());
                reader.offset += length;
                return true;
            }
            case SerializationDataType::Boolean: {
                uint8_t value = 0;
                if (!ReadRaw(reader, &value, sizeof(value))) {
                    return false;
                }

                node.data.boolean = value != 0;
                return true;
            }
            case SerializationDataType::Integer: {
                uint64_t value = 0;
                if (!ReadVarUInt(reader, value)) {
                    return false;
                }

                node.data.integer = static_cast<int64_t>(value >> 1) ^ -static_cast<int64_t>(value & 1);
                return true;
            }
            case SerializationDataType::Floating: {
                std::array<uint8_t, sizeof(uint32_t)> raw = { };
                if (!ReadRaw(reader, raw.data(), raw.size())) {
                    return false;
                }

                uint32_t bits = 0;
                for (uint32_t i = 0; i < raw.size(); ++i) {
                    bits |= static_cast<uint32_t>(raw[i]) << (i * 8);
                }

                memcpy(&node.data.floating, &bits, sizeof(bits));
                return true;
            }
            case SerializationDataType::Double: {
                std::array<uint8_t, sizeof(uint64_t)> raw = { };
                if (!ReadRaw(reader, raw.data(), raw.size())) {
                    return false;
                }

                uint64_t bits = 0;
                for (uint32_t i = 0; i < raw.size(); ++i) {
                    bits |= static_cast<uint64_t>(raw[i]) << (i * 8);
                }

                memcpy(&node.data.floatingDouble, &bits, sizeof(bits));
                return true;
            }
            default:
                return true;
        }
    }

    void BinaryISerialization::WriteVarUInt(Vector<uint8_t>& bytes, uint64_t value) {
        while (value >= 0x80) {
            bytes.emplace_back(static_cast<uint8_t>(value | 0x80));
            value >>= 7;
        }

        bytes.emplace_back(static_cast<uint8_t>(value));
    }

    void BinaryISerialization::WriteRaw(Vector<uint8_t>& bytes, const void* pData, SizeType size) {
        if (size == 0) {
            return;
        }

        const SizeType offset = bytes.size();

        /// resize выделяет ровно запрошенное, при частом дописывании это квадратичное копирование
        if (offset + size > bytes.capacity()) {
            bytes.reserve(SR_MAX(offset + size, bytes.capacity() * 2));
        }

        bytes.resize(offset + size);
        memcpy(bytes.data() + offset, pData, size);
    }

    bool BinaryISerialization::ReadVarUInt(Reader& reader, uint64_t& value) {
        value = 0;

        for (uint32_t shift = 0; shift < 64; shift += 7) {
            uint8_t byte = 0;
            if (!ReadRaw(reader, &byte, sizeof(byte))) {
                return false;
            }

            value |= static_cast<uint64_t>(byte & 0x7F) << shift;

            if ((byte & 0x80) == 0) {
                return true;
            }
        }

        return false;
    }

    bool BinaryISerialization::ReadRaw(Reader& reader, void* pData, SizeType size) {
        if (size > reader.size - reader.offset) {
            return false;
        }

        memcpy(pData, reader.pData + reader.offset, size);
        reader.offset += size;

        return true;
    }

    /// ========================================== BinarySerializer ====================================================

    BinarySerializer::BinarySerializer() {
        m_root.id = SerializationId::Create("Root");
        m_root.type = SerializationDataType::Root;
    }

    void BinarySerializer::Reset() {
        /// Узлы лежат в пулах: дерево отпускается до сброса пулов, иначе новые узлы перезапишут живой буфер
        m_root.children = Vector<SerializationNode>(GetNodesPool());
        m_stringsPool->ResetMemory();
        m_nodesPool->ResetMemory();
        m_stack.resize(1);
        m_walker.resize(1);
    }

    std::unique_ptr<IDeserializer> BinarySerializer::CreateDeserializer() const {
        SR_TRACY_ZONE;

        auto&& pDeserializer = std::make_unique<BinaryDeserializer>();
        pDeserializer->m_root = m_root;
        pDeserializer->SetDontLoadTags(GetDontSaveTags());

        return pDeserializer;
    }

    /// ========================================= BinaryDeserializer ===================================================

    bool BinaryDeserializer::LoadFromFile(const SR_UTILS_NS::Path& path) {
        SR_TRACY_ZONE;

        if (!path.IsFile()) {
            SR_ERROR("BinaryDeserializer::LoadFromFile() : path is not a file!\n\tPath: {}", path);
            return false;
        }

        String buffer;
        FileSystem::ReadFile(path, buffer);

        if (!LoadFromString(buffer)) {
            SR_ERROR("BinaryDeserializer::LoadFromFile() : corrupted data!\n\tPath: {}", path);
            return false;
        }

        return true;
    }

    bool BinaryDeserializer::LoadFromString(const String& str) {
        return LoadFromBytes(reinterpret_cast<const uint8_t*>(str.data()), str.size());
    }

    bool BinaryDeserializer::LoadFromBytes(const uint8_t* pData, SizeType size) {
        SR_TRACY_ZONE;

        Reader reader;
        reader.pData = pData;
        reader.size = size;

        std::array<uint8_t, BINARY_SERIALIZATION_HEADER.size()> header = { };
        if (!ReadRaw(reader, header.data(), header.size()) || header != BINARY_SERIALIZATION_HEADER) {
            return false;
        }

        m_root.Clear();
        m_root.children = Vector<SerializationNode>(GetNodesPool());

        if (!DecodeNode(reader, m_root, 0) || reader.offset != reader.size || m_root.type != SerializationDataType::Root) {
            m_root.Clear();
            m_root.type = SerializationDataType::Root;
            return false;
        }

        ResetWalker();

        return true;
    }

    void BinaryDeserializer::ReportError(const String& message) {
        SR_ERROR("BinaryDeserializer::ReportError() : {}", message);
    }
}
