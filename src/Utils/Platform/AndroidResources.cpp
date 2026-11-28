//
// Created by Monika on 28.11.2026.
//

#include <Utils/Platform/AndroidResources.h>

namespace SR_UTILS_NS {
    uint16_t AndroidResourceTable::Read16(SizeType offset) const {
        return static_cast<uint8_t>(m_data[offset]) | (static_cast<uint8_t>(m_data[offset + 1]) << 8);
    }

    uint32_t AndroidResourceTable::Read32(SizeType offset) const {
        return Read16(offset) | (static_cast<uint32_t>(Read16(offset + 2)) << 16);
    }

    bool AndroidResourceTable::ReadChunk(SizeType offset, SizeType end, uint16_t& type, uint16_t& headerSize, uint32_t& size) const {
        if (end > m_data.size() || offset > end || end - offset < 8) {
            return false;
        }
        type = Read16(offset);
        headerSize = Read16(offset + 2);
        size = Read32(offset + 4);
        return headerSize >= 8 && size >= headerSize && size <= end - offset;
    }

    bool AndroidResourceTable::Load(StringView data) {
        m_data = data;
        m_globalStrings.clear();
        m_files.clear();

        uint16_t type = 0;
        uint16_t headerSize = 0;
        uint32_t size = 0;
        if (!ReadChunk(0, m_data.size(), type, headerSize, size) || type != ChunkTable || headerSize < 12) {
            return false;
        }

        bool globalStringsLoaded = false;
        SizeType offset = headerSize;
        while (offset < size) {
            uint16_t childType = 0;
            uint16_t childHeaderSize = 0;
            uint32_t childSize = 0;
            if (!ReadChunk(offset, size, childType, childHeaderSize, childSize)) {
                return false;
            }

            if (childType == ChunkStringPool && !globalStringsLoaded) {
                if (!LoadStringPool(offset, m_globalStrings)) {
                    return false;
                }
                globalStringsLoaded = true;
            }
            else if (childType == ChunkPackage) {
                if (!globalStringsLoaded || !LoadPackage(offset, childHeaderSize, childSize)) {
                    return false;
                }
            }

            offset += childSize;
        }

        return globalStringsLoaded;
    }

    bool AndroidResourceTable::LoadStringPool(SizeType offset, Vector<String>& strings) const {
        uint16_t type = 0;
        uint16_t headerSize = 0;
        uint32_t size = 0;
        if (!ReadChunk(offset, m_data.size(), type, headerSize, size) || type != ChunkStringPool || headerSize < 28) {
            return false;
        }

        const uint32_t count = Read32(offset + 8);
        const bool utf8 = (Read32(offset + 16) & 0x100) != 0;
        const uint32_t stringsStart = Read32(offset + 20);
        const uint32_t stylesStart = Read32(offset + 24);
        if (headerSize + static_cast<uint64_t>(count) * 4 > size || stringsStart > size) {
            return false;
        }
        const SizeType end = offset + (stylesStart != 0 && stylesStart < size ? stylesStart : size);

        strings.clear();
        strings.reserve(count);

        for (uint32_t i = 0; i < count; ++i) {
            SizeType position = offset + stringsStart + Read32(offset + headerSize + i * 4ull);
            auto&& text = strings.emplace_back();

            if (utf8) {
                /// UTF-8 strings store the character count first, then the byte count.
                uint32_t length = 0;
                for (uint32_t pass = 0; pass < 2; ++pass) {
                    if (position >= end) {
                        return false;
                    }
                    length = static_cast<uint8_t>(m_data[position++]);
                    if (length & 0x80) {
                        if (position >= end) {
                            return false;
                        }
                        length = ((length & 0x7F) << 8) | static_cast<uint8_t>(m_data[position++]);
                    }
                }
                if (position > end || length > end - position) {
                    return false;
                }
                text = StringView(m_data.data() + position, length);
                continue;
            }

            if (position > end || end - position < 2) {
                return false;
            }
            uint32_t length = Read16(position);
            position += 2;
            if (length & 0x8000) {
                if (end - position < 2) {
                    return false;
                }
                length = ((length & 0x7FFF) << 16) | Read16(position);
                position += 2;
            }
            if (position > end || length * 2ull > end - position) {
                return false;
            }

            /// Resource file paths are ASCII, other characters are only kept as placeholders.
            text.reserve(length);
            for (uint32_t j = 0; j < length; ++j) {
                const uint16_t value = Read16(position + j * 2ull);
                text += value < 128 ? static_cast<char>(value) : '?';
            }
        }

        return true;
    }

    bool AndroidResourceTable::LoadPackage(SizeType offset, uint16_t headerSize, uint32_t size) {
        if (headerSize < 284) {
            return false;
        }

        const uint32_t typeStrings = Read32(offset + 268);
        const uint32_t keyStrings = Read32(offset + 276);
        if (typeStrings >= size || keyStrings >= size) {
            return false;
        }

        Vector<String> types;
        Vector<String> keys;
        if (!LoadStringPool(offset + typeStrings, types) || !LoadStringPool(offset + keyStrings, keys)) {
            return false;
        }

        const SizeType end = offset + size;
        SizeType child = offset + headerSize;
        while (child < end) {
            uint16_t childType = 0;
            uint16_t childHeaderSize = 0;
            uint32_t childSize = 0;
            if (!ReadChunk(child, end, childType, childHeaderSize, childSize)) {
                return false;
            }
            if (childType == ChunkType && !LoadType(child, childHeaderSize, childSize, types, keys)) {
                return false;
            }
            child += childSize;
        }

        return true;
    }

    bool AndroidResourceTable::LoadType(SizeType offset, uint16_t headerSize, uint32_t size, const Vector<String>& types, const Vector<String>& keys) {
        if (headerSize < 20) {
            return false;
        }

        const uint8_t typeId = static_cast<uint8_t>(m_data[offset + 8]);
        const uint8_t flags = static_cast<uint8_t>(m_data[offset + 9]);
        const uint32_t entryCount = Read32(offset + 12);
        const uint32_t entriesStart = Read32(offset + 16);
        if (typeId == 0 || typeId > types.size() || entriesStart > size) {
            return false;
        }

        const bool sparse = (flags & TypeFlagSparse) != 0;
        const bool offset16 = !sparse && (flags & TypeFlagOffset16) != 0;
        /// Sparse tables store pairs of 16-bit entry index and 16-bit offset.
        const SizeType offsetSize = offset16 ? 2 : 4;
        if (headerSize + static_cast<uint64_t>(entryCount) * offsetSize > entriesStart) {
            return false;
        }

        const SizeType entries = offset + entriesStart;
        const SizeType end = offset + size;

        for (uint32_t i = 0; i < entryCount; ++i) {
            const SizeType position = offset + headerSize + i * offsetSize;
            uint64_t entryOffset = 0;
            if (sparse) {
                entryOffset = Read16(position + 2) * 4ull;
            }
            else if (offset16) {
                const uint16_t value = Read16(position);
                if (value == NoEntry16) {
                    continue;
                }
                entryOffset = value * 4ull;
            }
            else {
                const uint32_t value = Read32(position);
                if (value == NoEntry) {
                    continue;
                }
                entryOffset = value;
            }

            if (entryOffset > end - entries || end - entries - entryOffset < 8) {
                return false;
            }
            const SizeType entry = entries + entryOffset;
            const uint16_t entrySize = Read16(entry);
            const uint16_t entryFlags = Read16(entry + 2);

            uint32_t key = 0;
            uint8_t dataType = 0;
            uint32_t value = 0;
            if (entryFlags & EntryFlagCompact) {
                key = entrySize;
                dataType = static_cast<uint8_t>(entryFlags >> 8);
                value = Read32(entry + 4);
            }
            else {
                if (entryFlags & EntryFlagComplex) {
                    continue;
                }
                const SizeType valuePosition = entry + entrySize;
                if (entrySize < 8 || valuePosition > end || end - valuePosition < 8) {
                    return false;
                }
                key = Read32(entry + 4);
                dataType = static_cast<uint8_t>(m_data[valuePosition + 3]);
                value = Read32(valuePosition + 4);
            }

            if (dataType != ValueTypeString || value >= m_globalStrings.size() || key >= keys.size()) {
                continue;
            }

            auto&& path = m_globalStrings[value];
            if (!path.ToStringView().starts_with("res/")) {
                continue;
            }

            auto&& file = m_files.emplace_back();
            file.type = types[typeId - 1];
            file.name = keys[key];
            file.path = path;
            file.offsetPosition = position;
            file.offset16 = offset16;
            file.removable = !sparse;
        }

        return true;
    }

    Vector<String> AndroidResourceTable::GetFiles(StringView type, StringView name) const {
        Vector<String> result;
        for (auto&& file : m_files) {
            if (file.type.ToStringView() != type || file.name.ToStringView() != name) {
                continue;
            }

            bool exists = false;
            for (auto&& path : result) {
                exists |= path == file.path;
            }
            if (!exists) {
                result.emplace_back(file.path);
            }
        }
        return result;
    }

    uint32_t AndroidResourceTable::RemoveFiles(StringView type, StringView name, StringView extension) {
        uint32_t removed = 0;
        for (SizeType i = m_files.size(); i > 0; --i) {
            auto&& file = m_files[i - 1];
            if (!file.removable || file.type.ToStringView() != type || file.name.ToStringView() != name ||
                !file.path.ToStringView().ends_with(extension))
            {
                continue;
            }

            if (file.offset16) {
                m_data[file.offsetPosition] = static_cast<char>(0xFF);
                m_data[file.offsetPosition + 1] = static_cast<char>(0xFF);
            }
            else {
                for (uint32_t j = 0; j < 4; ++j) {
                    m_data[file.offsetPosition + j] = static_cast<char>(0xFF);
                }
            }

            m_files.erase(m_files.begin() + static_cast<int64_t>(i - 1));
            ++removed;
        }
        return removed;
    }
}
