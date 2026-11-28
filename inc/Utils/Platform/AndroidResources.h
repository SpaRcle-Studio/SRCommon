//
// Created by Monika on 28.11.2026.
//

#ifndef SR_ENGINE_UTILS_ANDROID_RESOURCES_H
#define SR_ENGINE_UTILS_ANDROID_RESOURCES_H

#include <Utils/Types/String.h>
#include <Utils/Types/Vector.h>

namespace SR_UTILS_NS {
    /// Reads file references from a compiled Android resource table (resources.arsc) and can drop them.
    class SR_COMMON_DLL_API AndroidResourceTable {
        static constexpr uint16_t ChunkStringPool = 0x0001;
        static constexpr uint16_t ChunkTable = 0x0002;
        static constexpr uint16_t ChunkPackage = 0x0200;
        static constexpr uint16_t ChunkType = 0x0201;
        static constexpr uint8_t TypeFlagSparse = 0x01;
        static constexpr uint8_t TypeFlagOffset16 = 0x02;
        static constexpr uint16_t EntryFlagComplex = 0x0001;
        static constexpr uint16_t EntryFlagCompact = 0x0008;
        static constexpr uint8_t ValueTypeString = 0x03;
        static constexpr uint32_t NoEntry = 0xFFFFFFFF;
        static constexpr uint16_t NoEntry16 = 0xFFFF;

        struct FileEntry {
            String type;
            String name;
            String path;
            SizeType offsetPosition = 0;
            bool offset16 = false;
            bool removable = false;
        };

    public:
        bool Load(StringView data);

        SR_NODISCARD Vector<String> GetFiles(StringView type, StringView name) const;
        /// Removes configurations of the resource whose file has the given extension. Returns the removed count.
        uint32_t RemoveFiles(StringView type, StringView name, StringView extension);

        SR_NODISCARD const String& GetData() const { return m_data; }

    private:
        SR_NODISCARD uint16_t Read16(SizeType offset) const;
        SR_NODISCARD uint32_t Read32(SizeType offset) const;
        SR_NODISCARD bool ReadChunk(SizeType offset, SizeType end, uint16_t& type, uint16_t& headerSize, uint32_t& size) const;

        bool LoadStringPool(SizeType offset, Vector<String>& strings) const;
        bool LoadPackage(SizeType offset, uint16_t headerSize, uint32_t size);
        bool LoadType(SizeType offset, uint16_t headerSize, uint32_t size, const Vector<String>& types, const Vector<String>& keys);

    private:
        String m_data;
        Vector<String> m_globalStrings;
        Vector<FileEntry> m_files;

    };
}

#endif //SR_ENGINE_UTILS_ANDROID_RESOURCES_H
