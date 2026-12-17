//
// Created by Monika on 17.12.2026.
//

#ifndef SR_ENGINE_UTILS_REDIRECT_VFS_BACKEND_H
#define SR_ENGINE_UTILS_REDIRECT_VFS_BACKEND_H

#include <Utils/FileSystem/IVFSBackend.h>

namespace SR_UTILS_NS {
    /// Папка другого бекенда под своим виртуальным путём, только на чтение: у архива и assets нет физических папок,
    /// которые можно смонтировать отдельно. Исходный бекенд должен жить не меньше этого.
    class SR_COMMON_DLL_API RedirectVFSBackend : public IVFSBackend {
    public:
        /// folder - путь папки в исходном бекенде
        RedirectVFSBackend(const IVFSBackend* pSource, StringView folder)
            : m_pSource(pSource)
            , m_folder(folder)
        { }

    public:
        SR_NODISCARD bool ReadSupports() const override { return m_pSource->ReadSupports(); }
        SR_NODISCARD bool WriteSupports() const override { return false; }
        SR_NODISCARD FSItemType GetType(StringView path) const override;
        SR_NODISCARD File OpenFile(StringView path, FileMode mode) const override;

        void Delete(StringView path) const override;
        void Enumerate(StringView directory, const EnumerateCallback& callback, bool recursive) const override;
        void ResolveVirtualPath(StringView virtualPath, String& outRealPath) const override;

    private:
        SR_NODISCARD String ToSource(StringView path) const;

    private:
        const IVFSBackend* m_pSource = nullptr;
        String m_folder;

    };
}

#endif //SR_ENGINE_UTILS_REDIRECT_VFS_BACKEND_H
