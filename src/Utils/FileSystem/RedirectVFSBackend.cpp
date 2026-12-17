//
// Created by Monika on 17.12.2026.
//

#include <Utils/FileSystem/RedirectVFSBackend.h>
#include <Utils/FileSystem/File.h>
#include <Utils/Profile/TracyContext.h>

namespace SR_UTILS_NS {
    String RedirectVFSBackend::ToSource(StringView path) const {
        path.remove_prefix(GetVirtualPath().size());
        String result = m_folder;
        result += path;
        return result;
    }

    FSItemType RedirectVFSBackend::GetType(StringView path) const {
        return m_pSource->GetType(ToSource(path).ToStringView());
    }

    File RedirectVFSBackend::OpenFile(StringView path, FileMode mode) const {
        if (SR_MATH_NS::IsMaskIncludedSubMask(mode, FileMode::Write)) {
            return File();
        }
        return m_pSource->OpenFile(ToSource(path).ToStringView(), mode);
    }

    void RedirectVFSBackend::Delete(StringView path) const {
        SRHalt("RedirectVFSBackend::Delete() : not supported!");
    }

    void RedirectVFSBackend::Enumerate(StringView directory, const EnumerateCallback& callback, bool recursive) const {
        SR_TRACY_ZONE;

        String path;
        m_pSource->Enumerate(ToSource(directory).ToStringView(), [this, &callback, &path](const VFSEntry& entry) {
            StringView relativePath = entry.relativePath;
            if (!relativePath.starts_with(m_folder.ToStringView())) {
                return;
            }
            relativePath.remove_prefix(m_folder.size());

            path = GetVirtualPath();
            path += relativePath;

            VFSEntry redirected = entry;
            redirected.fullPath = path.ToStringView();
            redirected.relativePath = path.ToStringView();
            callback(redirected);
        }, recursive);
    }

    void RedirectVFSBackend::ResolveVirtualPath(StringView virtualPath, String& outRealPath) const {
        m_pSource->ResolveVirtualPath(ToSource(virtualPath).ToStringView(), outRealPath);
    }
}
