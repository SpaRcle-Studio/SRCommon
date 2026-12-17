//
// Created by innerviewer on 2024-03-24.
//

#ifndef SR_ENGINE_RESOURCEEMBEDDER_H
#define SR_ENGINE_RESOURCEEMBEDDER_H

#include <Utils/stdInclude.h>
#include <Utils/FileSystem/Path.h>
#include <Utils/Types/Map.h>
#include <Utils/Types/FlatHashMap.h>

namespace SR_UTILS_NS {
    class SR_COMMON_DLL_API ResourceEmbedder {
        struct Resource {
            StringView compressedHex;
            uint64_t decompressedSize = 0;
        };
    public:
        static ResourceEmbedder& Instance();

    public:
        template<class T> bool RegisterResource() {
            Resource resource;
            resource.compressedHex = StringView(T::data, T::compressedSize);
            resource.decompressedSize = T::decompressedSize;
            m_resources[T::path] = resource;
            return true;
        }

        bool ExportAllResources();
        bool ExportAllResources(const SR_UTILS_NS::Path& newDirectory);

        static bool ExportToFile(StringView path, const Resource& resource, const SR_UTILS_NS::Path& newDirectory);
        bool ExportToFile(const SR_UTILS_NS::Path& path);

        static bool ExportToMemory(StringView data);

    private:
        SR_NODISCARD static String HexToBytes(StringView hex);
        SR_NODISCARD static String Decompress(const Resource& resource);

    private:
        SR_HTYPES_NS::FlatHashMap<StringView, Resource> m_resources;
    };
}

#endif //SR_ENGINE_RESOURCEEMBEDDER_H
