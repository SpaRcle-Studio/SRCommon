//
// Created by Monika on 02.03.2026.
//

#include <Utils/FileSystem/VFS.h>
#include <Utils/FileSystem/FileSystem.h>
#include <Utils/FileSystem/IVFSBackend.h>
#include <Utils/Types/LockGuard.h>
#include <Utils/Platform/Platform.h>
#include <Utils/Memory/MemoryLiterals.h>
#include <Utils/Memory/Allocator.h>

#include <Codegen/VFS.generated.hpp>

namespace SR_UTILS_NS {
    struct VFSThreadLocal {
        struct EnumerationCache {
            MonotonicAllocator allocator{8_KB};
            EnumerationCache* pNested = nullptr;
            bool active = false;

            ~EnumerationCache() {
                delete pNested;
            }
        };

        EnumerationCache cache;
        String resolvePathVirtualPath;
        String resolvePathResolvedPath;
        String resolvedPathBuffer;
        String unresolvedPath;
    };
    static SR_THREAD_LOCAL VFSThreadLocal gVFSThreadLocal;

    bool VFS::IsExists(StringView path) const {
        SR_TRACY_ZONE;
        std::shared_lock lock(m_mountsMutex);
        return std::ranges::any_of(m_mounts, [&](const VFSMount& mount) {
            return mount.pBackend->IsApplicable(path) && mount.pBackend->GetType(path) != FSItemType::Undefined;
        });
    }

    bool VFS::IsFileExists(StringView path) const {
        SR_TRACY_ZONE;
        std::shared_lock lock(m_mountsMutex);
        return std::ranges::any_of(m_mounts, [&](const VFSMount& mount) {
            return mount.pBackend->IsApplicable(path) && mount.pBackend->GetType(path) == FSItemType::File;
        });
    }

    bool VFS::IsFolderExists(StringView path) const {
        SR_TRACY_ZONE;
        std::shared_lock lock(m_mountsMutex);
        return std::ranges::any_of(m_mounts, [&](const VFSMount& mount) {
            return mount.pBackend->IsApplicable(path) && mount.pBackend->GetType(path) == FSItemType::Folder;
        });
    }

    File VFS::OpenFile(const Path& path, FileMode mode) {
        return OpenFile(path.ToStringView(), mode);
    }

    File VFS::OpenFile(const String& path, FileMode mode) {
        return OpenFile(StringView(path), mode);
    }

    File VFS::OpenFile(StringView path, FileMode mode) {
        SR_TRACY_ZONE;

        const bool isRead = SR_MATH_NS::IsMaskIncludedSubMask(mode, FileMode::Read);
        const bool isWrite = SR_MATH_NS::IsMaskIncludedSubMask(mode, FileMode::Write);

        std::shared_lock readLock(m_mountsMutex, std::defer_lock);
        std::unique_lock writeLock(m_mountsMutex, std::defer_lock);
        if (isWrite && SR_MATH_NS::IsMaskIncludedSubMask(mode, FileMode::Lock)) {
            writeLock.lock();
        }
        else {
            readLock.lock();
        }

        if (isWrite && !isRead) {
            auto&& pBackend = FindWriteBackend(path);
            return pBackend ? pBackend->OpenFile(path, mode) : File();
        }

        for (auto&& mount : m_mounts) {
            if (isRead && !mount.pBackend->ReadSupports()) {
                continue;
            }

            if (isWrite && !mount.pBackend->WriteSupports()) {
                continue;
            }

            if (mount.pBackend->IsApplicable(path)) {
                if (isRead && mount.pBackend->GetType(path) != FSItemType::File) {
                    continue;
                }
                return mount.pBackend->OpenFile(path, mode);
            }
        }

        return File();
    }

    IVFSBackend* VFS::FindWriteBackend(StringView path) const {
        StringView folder = path;
        if (auto&& slashPos = folder.find_last_of('/'); slashPos != StringView::npos) {
            folder = folder.substr(0, slashPos);
        }

        IVFSBackend* pMain = nullptr;
        IVFSBackend* pOverlay = nullptr;

        for (auto&& mount : m_mounts) {
            if (!mount.pBackend->WriteSupports() || !mount.pBackend->IsApplicable(path)) {
                continue;
            }
            if (mount.pBackend->GetType(path) == FSItemType::File) {
                return mount.pBackend;
            }
            if (!mount.overlay) {
                pMain = pMain ? pMain : mount.pBackend;
            }
            else if (!pOverlay && mount.pBackend->GetType(folder) == FSItemType::Folder) {
                pOverlay = mount.pBackend;
            }
        }

        if (pMain && pOverlay) {
            return pMain->GetType(folder) == FSItemType::Folder ? pMain : pOverlay;
        }
        return pMain ? pMain : pOverlay;
    }

    IVFSBackend* VFS::FindBackend(StringView path) const {
        SR_TRACY_ZONE;
        std::shared_lock lock(m_mountsMutex);
        for (auto&& mount : m_mounts) {
            if (!mount.overlay && mount.pBackend->IsApplicable(path) && mount.pBackend->GetType(path) != FSItemType::Undefined) {
                return mount.pBackend;
            }
        }
        return nullptr;
    }

    void VFS::Hide(StringView folder) {
        std::unique_lock lock(m_mountsMutex);
        m_hiddenFolders.emplace_back(folder);
    }

    bool VFS::IsHidden(StringView path) const {
        std::shared_lock lock(m_mountsMutex);
        return IsHiddenInternal(path);
    }

    bool VFS::IsHiddenInternal(StringView path) const {
        for (auto&& folder : m_hiddenFolders) {
            if (path.starts_with(folder.ToStringView()) && (path.size() == folder.size() || path[folder.size()] == '/')) {
                return true;
            }
        }
        return false;
    }

    void VFS::CloseFile(PassKey<FileImpl>, FileImpl* pImpl) {
        SR_TRACY_ZONE;
        SR_LOCK_GUARD;
        pImpl->Close();
        if (!m_handles.Remove(pImpl)) {
            SRHalt("VFS::CloseFile() : failed to remove handle!");
        }
        delete pImpl;
    }

    void VFS::RegisterHandle(PassKey<File>, FileImpl* pImpl) {
        SR_TRACY_ZONE;
        SR_LOCK_GUARD;
        if (!m_handles.Add(pImpl)) {
            SRHalt("VFS::RegisterHandle() : failed to add handle!");
        }
    }

    void VFS::Enumerate(StringView directory, const SR_HTYPES_NS::Function<void(const VFSEntry&)>& callback, bool recursive, bool withOverlays) const {
        SR_TRACY_ZONE;
        auto&& pCache = &gVFSThreadLocal.cache;
        while (pCache->active) {
            if (!pCache->pNested) {
                pCache->pNested = new VFSThreadLocal::EnumerationCache();
            }
            pCache = pCache->pNested;
        }

        struct EnumerationScope {
            VFSThreadLocal::EnumerationCache& cache;

            ~EnumerationScope() {
                cache.allocator.ResetMemory();
                cache.active = false;
            }
        } scope{*pCache};
        pCache->active = true;

        struct EnumerationData {
            MonotonicAllocator& allocator;
            Vector<VFSEntry> entries{&allocator};
            SortedVector<StringView> paths{&allocator};
        } data{pCache->allocator};
        {
            std::shared_lock lock(m_mountsMutex);
            const bool isHidingEnabled = !m_hiddenFolders.empty() && !IsHiddenInternal(directory);
            auto&& callbackWrapper = [this, &data, isHidingEnabled](const VFSEntry& entry) {
                SR_TRACY_ZONE_N("Callback wrapper");
                if (data.paths.Contains(entry.relativePath) || (isHidingEnabled && IsHiddenInternal(entry.relativePath))) {
                    return;
                }

                VFSEntry item;
                item.name = String(entry.name, &data.allocator);
                item.extension = String(entry.extension, &data.allocator);
                item.fullPath = String(entry.fullPath, &data.allocator);
                item.relativePath = String(entry.relativePath, &data.allocator);
                item.type = entry.type;
                data.paths.Add(item.relativePath);
                data.entries.emplace_back(item);
            };

            for (auto&& mount : m_mounts) {
                if ((withOverlays || !mount.overlay) && mount.pBackend->IsApplicable(directory)) {
                    mount.pBackend->Enumerate(directory, callbackWrapper, recursive);
                }
            }
        }

        for (const VFSEntry& entry : data.entries) {
            SR_TRACY_ZONE_N("Callback");
            callback(entry);
        }
    }

    void VFS::ReadLayers(StringView path, Vector<VFSLayerFile>& files) const {
        SR_TRACY_ZONE;
        files.clear();

        std::shared_lock lock(m_mountsMutex);
        Vector<String> paths;

        for (SizeType i = m_mounts.size(); i > 0; --i) {
            auto&& pBackend = m_mounts[i - 1].pBackend;
            if (!pBackend->ReadSupports() || !pBackend->IsApplicable(path)) {
                continue;
            }

            paths.clear();
            const FSItemType type = pBackend->GetType(path);
            if (type == FSItemType::File) {
                paths.emplace_back(path);
            }
            else if (type == FSItemType::Folder) {
                pBackend->Enumerate(path, [&paths](const VFSEntry& entry) {
                    if (entry.type == FSItemType::File) {
                        paths.emplace_back(entry.relativePath);
                    }
                }, true);
            }

            for (auto&& filePath : paths) {
                auto&& file = pBackend->OpenFile(filePath.ToStringView(), FileMode::Read);
                if (!file) {
                    SR_ERROR("VFS::ReadLayers() : failed to open \"{}\"!", filePath);
                    continue;
                }

                VFSLayerFile& layerFile = files.emplace_back();
                layerFile.layer = static_cast<uint32_t>(m_mounts.size() - i);
                layerFile.path = filePath;
                layerFile.source = file.GetPhysicalPath().empty() ? filePath.ToStringView() : file.GetPhysicalPath();
                file.Read(layerFile.data);
            }
        }
    }

    void VFS::Delete(StringView path) {
        SR_TRACY_ZONE;
        std::unique_lock lock(m_mountsMutex);

        SR_LOG("VFS::Delete() : deleting path \"{}\"...", path);

        for (auto&& mount : m_mounts) {
            if (!mount.pBackend->WriteSupports()) {
                continue;
            }
            if (mount.pBackend->IsApplicable(path)) {
                if (mount.pBackend->GetType(path) == FSItemType::Undefined) {
                    continue;
                }
                mount.pBackend->Delete(path);
            }
        }
    }

    void VFS::Mount(StringView virtualPath, IVFSBackend* pBackend, int32_t priority, bool permanent) {
        AddMount(virtualPath, VFSMount{ pBackend, priority, permanent });
    }

    void VFS::MountOverlay(StringView virtualPath, IVFSBackend* pBackend, int32_t priority) {
        AddMount(virtualPath, VFSMount{ pBackend, priority, false, true });
    }

    void VFS::AddMount(StringView virtualPath, const VFSMount& mount) {
        SR_TRACY_ZONE;
        std::unique_lock lock(m_mountsMutex);

        auto&& pBackend = mount.pBackend;
        const int32_t priority = mount.priority;
        String modeLog = "R{}/W{}"_format(pBackend->ReadSupports() ? "+" : "-", pBackend->WriteSupports() ? "+" : "-");

        StringView realPath = pBackend->GetRealPath();
        if (virtualPath.empty()) {
            if (realPath.empty()) {
                SR_LOG("VFS::Mount() : mounting {} root virtual path with priority {}...", modeLog, priority);
            }
            else {
                SR_LOG("VFS::Mount() : mounting {} root ({}) virtual path with priority {}...", modeLog, realPath, priority);
            }
        }
        else {
            if (realPath.empty()) {
                SR_LOG("VFS::Mount() : mounting {} virtual path \"{}\" with priority {}...", modeLog, virtualPath, priority);
            }
            else {
                SR_LOG("VFS::Mount() : mounting {} virtual path \"{}\" ({}) with priority {}...", modeLog, virtualPath, realPath, priority);
            }
        }

        pBackend->SetVirtualPath({}, virtualPath);
        m_mounts.emplace_back(mount);
        std::stable_sort(m_mounts.begin(), m_mounts.end(), [](const VFSMount& lhs, const VFSMount& rhs) {
            return lhs.priority > rhs.priority;
        });
    }

    void VFS::Unmount(IVFSBackend* pBackend) {
        SR_TRACY_ZONE;
        std::unique_lock lock(m_mountsMutex);
        SR_LOG("VFS::Unmount() : unmounting virtual path \"{}\" (\"{}\")...", pBackend->GetVirtualPath(), pBackend->GetRealPath());
        for (auto&& it = m_mounts.begin(); it != m_mounts.end(); ++it) {
            if (it->pBackend == pBackend) {
                m_mounts.erase(it);
                return;
            }
        }
        SRHalt("VFS::Unmount() : backend not found!");
    }

    void VFS::DeInitialize() {
        SR_TRACY_ZONE;
        std::unique_lock lock(m_mountsMutex);
        SR_LOCK_GUARD;

        for (auto&& mount : m_mounts) {
            if (mount.pBackend) {
                delete mount.pBackend;
            }
        }

        if (!m_handles.empty()) {
            SRHalt("VFS::DeInitialize() : there are still open handles!");
            for (auto&& pHandle : m_handles) {
                pHandle->Close();
                delete pHandle;
            }
            m_handles.clear();
        }

        m_mounts.clear();
    }

    bool VFS::IsSingletonCanBeDestroyed() const {
        return false;
    }

    void VFS::UnmountAll() {
        SR_TRACY_ZONE;
        std::unique_lock lock(m_mountsMutex);
        SR_LOG("VFS::UnmountAll() : unmounting all mounts...");
        m_hiddenFolders.clear();
        for (auto&& iterator = m_mounts.begin(); iterator != m_mounts.end();) {
            if (iterator->permanent) {
                ++iterator;
                continue;
            }
            SR_LOG("VFS::UnmountAll() : unmounting \"{}\" mount...", iterator->pBackend->GetVirtualPath());
            iterator = m_mounts.erase(iterator);
        }
    }

    bool VFS::HaveMount(StringView virtualPath) const {
        SR_TRACY_ZONE;
        std::shared_lock lock(m_mountsMutex);
        return std::ranges::any_of(m_mounts, [&](const VFSMount& mount) {
            return virtualPath == mount.pBackend->GetVirtualPath();
        });
    }

    bool VFS::ResolvePath(String& path, FileMode mode, bool reportError) const {
        SR_TRACY_ZONE;
        std::shared_lock lock(m_mountsMutex);
        gVFSThreadLocal.resolvePathVirtualPath = path;

        /// папка есть и в основной точке, и в дополняющих: её путь - основной, иначе рядом с ней писали бы в мод
        String overlayFolder;

        for (auto&& mount : m_mounts) {
            const bool isRead = SR_MATH_NS::IsMaskIncludedSubMask(mode, FileMode::Read);
            const bool isWrite = SR_MATH_NS::IsMaskIncludedSubMask(mode, FileMode::Write);

            if (isRead && !mount.pBackend->ReadSupports()) {
                continue;
            }
            if (isWrite && !mount.pBackend->WriteSupports()) {
                continue;
            }

            if (mount.pBackend->IsApplicable(gVFSThreadLocal.resolvePathVirtualPath)) {
                mount.pBackend->ResolveVirtualPath(gVFSThreadLocal.resolvePathVirtualPath, path);
                const FSItemType type = SR_PLATFORM_NS::GetPathType(path);
                if (type == FSItemType::Undefined) {
                    continue;
                }
                if (mount.overlay && type == FSItemType::Folder) {
                    if (overlayFolder.empty()) {
                        overlayFolder = path;
                    }
                    continue;
                }
                return true;
            }
        }

        if (!overlayFolder.empty()) {
            path = overlayFolder;
            return true;
        }

        if (reportError) {
            SR_ERROR("VFS::ResolvePath() : no applicable backend found for virtual path \"{}\"!", path);
        }
        path.clear();
        return false;
    }

    void VFS::ForEachResolvedPath(StringView path, FileMode mode, const SR_HTYPES_NS::Function<void(const String&)>& callback) const {
        SR_TRACY_ZONE;

        String resolved;

        std::shared_lock lock(m_mountsMutex);

        const bool isRead = SR_MATH_NS::IsMaskIncludedSubMask(mode, FileMode::Read);
        const bool isWrite = SR_MATH_NS::IsMaskIncludedSubMask(mode, FileMode::Write);

        for (auto&& mount : m_mounts) {
            if ((isRead && !mount.pBackend->ReadSupports()) || (isWrite && !mount.pBackend->WriteSupports())) {
                continue;
            }

            if (!mount.pBackend->IsApplicable(path)) {
                continue;
            }

            resolved.clear();
            mount.pBackend->ResolveVirtualPath(path, resolved);
            if (SR_PLATFORM_NS::GetPathType(resolved) != FSItemType::Undefined) {
                callback(resolved);
            }
        }
    }

    bool VFS::ResolvePath(Path& path, FileMode mode, bool reportError) const {
        SR_TRACY_ZONE;
        auto&& resolvedPath = gVFSThreadLocal.resolvePathResolvedPath;
        resolvedPath = path.ToStringView();
        const bool res = ResolvePath(resolvedPath, mode, reportError);
        path = resolvedPath;
        return res;
    }

    bool VFS::WriteFileAtomic(StringView path, StringView data) {
        SR_TRACY_ZONE;
        static std::atomic<uint64_t> sequence = 0;
        const String temporary = "{}.tmp.{}.{}.{}"_format(path, reinterpret_cast<uintptr_t>(this),
            std::chrono::steady_clock::now().time_since_epoch().count(), sequence.fetch_add(1));

        /// временный файл лежит в той же точке монтирования, что и заменяемый
        std::shared_lock lock(m_mountsMutex);
        auto&& pBackend = FindWriteBackend(path);
        auto file = pBackend ? pBackend->OpenFile(temporary.ToStringView(), FileMode::Write) : File();
        if (!file) {
            return false;
        }
        const bool written = file.Write(data.data(), data.size()) == data.size();
        const bool flushed = file.Flush();
        const bool sized = file.GetSize() == data.size();
        file = File();
        if (written && flushed && sized && pBackend->ReplaceFile(temporary.ToStringView(), path)) {
            return true;
        }
        pBackend->Delete(temporary.ToStringView());
        SR_ERROR("VFS::WriteFileAtomic() : failed to publish {}", path);
        return false;
    }

    bool VFS::ReplaceFile(StringView source, StringView destination) {
        SR_TRACY_ZONE;
        std::shared_lock lock(m_mountsMutex);
        for (auto&& mount : m_mounts) {
            if (mount.pBackend->WriteSupports() && mount.pBackend->IsApplicable(source)
                && mount.pBackend->IsApplicable(destination) && mount.pBackend->GetType(source) == FSItemType::File) {
                return mount.pBackend->ReplaceFile(source, destination);
            }
        }
        return false;
    }

    bool VFS::Copy(StringView from, StringView to) {
        SR_TRACY_ZONE;

        SR_LOG("VFS::Copy() : copying from \"{}\" to \"{}\"...", from, to);

        auto&& copyFile = [&](StringView source, StringView destination) {
            auto&& sourceFile = OpenFile(source, FileMode::Read);
            auto&& destinationFile = OpenFile(destination, FileMode::Write);
            if (!sourceFile || !destinationFile) {
                SR_ERROR("VFS::Copy() : failed to open source or destination file!\n\tSource: {}\n\tDestination: {}", source, destination);
                return false;
            }
            char buffer[32_KiB];
            while (true) {
                auto bytesRead = sourceFile.Read(buffer, sizeof(buffer));
                if (bytesRead == 0) {
                    break;
                }
                if (destinationFile.Write(buffer, bytesRead) != bytesRead) {
                    SR_ERROR("VFS::Copy() : failed to write to destination file!\n\tDestination: {}", destination);
                    return false;
                }
            }
            const Path physicalSource(sourceFile.GetPhysicalPath());
            const Path physicalDestination(destinationFile.GetPhysicalPath());

            /// файлы нужно закрыть до копирования прав, иначе Windows не даст открыть их повторно
            sourceFile = File();
            destinationFile = File();

            if (!physicalSource.empty() && !physicalDestination.empty()) {
                SR_PLATFORM_NS::CopyPermissions(physicalSource, physicalDestination);
            }

            return true;
        };

        if (IsFileExists(from)) {
            return copyFile(from, to);
        }
        else if (IsFolderExists(from)) {
            Vector<Pair<Path, Path>> files;
            Enumerate(from, [&](const VFSEntry& entry) {
                if (entry.type == FSItemType::File) {
                    String destinationPath(to);
                    destinationPath += entry.relativePath.substr(from.size());
                    files.emplace_back(Path(entry.fullPath), Path(destinationPath));
                }
            }, true);
            for (const auto& file : files) {
                if (!copyFile(file.first.ToStringView(), file.second.ToStringView())) {
                    return false;
                }
            }
            return true;
        }
        SR_ERROR("VFS::Copy() : source path does not exist!\n\tSource: {}\n\tDestination: {}", from, to);
        return false;
    }

    bool VFS::CreateDirectories(StringView path) const {
        SR_TRACY_ZONE;
        std::unique_lock lock(m_mountsMutex);

        IVFSBackend* pTarget = nullptr;
        bool isInOverlay = false;
        for (auto&& mount : m_mounts) {
            if (!mount.pBackend->WriteSupports() || !mount.pBackend->IsApplicable(path)) {
                continue;
            }
            if (mount.overlay) {
                isInOverlay = isInOverlay || mount.pBackend->GetType(path) == FSItemType::Folder;
            }
            else {
                pTarget = mount.pBackend;
                break;
            }
        }

        /// пустая копия папки мода в основной точке забрала бы себе его новые файлы (FindWriteBackend)
        if (isInOverlay) {
            return true;
        }

        if (pTarget) {
            pTarget->ResolveVirtualPath(path, gVFSThreadLocal.resolvedPathBuffer);
            if (SR_PLATFORM_NS::CreateDirectories(gVFSThreadLocal.resolvedPathBuffer)) {
                return true;
            }
            SR_ERROR("VFS::CreateDirectories() : failed to create directories for path \"{}\"!", path);
            return false;
        }

        SR_ERROR("VFS::CreateDirectories() : no applicable backend found for virtual path \"{}\"!", path);
        return false;
    }

    void VFS::UnResolvePath(String& path) const {
        SR_TRACY_ZONE;
        std::shared_lock lock(m_mountsMutex);

        const VFSMount* pMount = nullptr;

        /// реальные папки точек монтирования вложены друг в друга (пакеты лежат внутри папки данных пользователя):
        /// абсолютный путь принадлежит точке с самой длинной совпадающей папкой, а не первой по приоритету
        if (SR_PLATFORM_NS::IsAbsolutePath(path)) {
            for (auto&& mount : m_mounts) {
                const StringView realPath = mount.pBackend->GetRealPath();
                if (realPath.empty() || !path.starts_with(realPath)) {
                    continue;
                }
                if (path.size() > realPath.size() && realPath.back() != '/' && path[realPath.size()] != '/') {
                    continue;
                }
                if (!mount.pBackend->IsApplicable(path)) {
                    continue;
                }
                if (!pMount || realPath.size() > pMount->pBackend->GetRealPath().size()) {
                    pMount = &mount;
                }
            }
        }

        if (!pMount) {
            for (auto&& mount : m_mounts) {
                if (mount.pBackend->IsApplicable(path)) {
                    pMount = &mount;
                    break;
                }
            }
        }

        if (!pMount) {
            SR_ERROR("VFS::UnResolvePath() : no applicable backend found for path \"{}\"!", path);
            path.clear();
            return;
        }

        auto&& realPath = pMount->pBackend->GetRealPath();
        if (path.starts_with(realPath)) {
            path.remove_prefix(realPath.size());
            if (!path.empty() && path.front() == '/') {
                path.remove_prefix(1);
            }
            if (!pMount->pBackend->GetVirtualPath().empty()) {
                path.insert(0, pMount->pBackend->GetVirtualPath());
                path.insert(pMount->pBackend->GetVirtualPath().size(), "/");
            }
        }
    }

    void VFS::UnResolvePath(Path& path) const {
        SR_TRACY_ZONE;
        auto&& unresolvedPath = gVFSThreadLocal.unresolvedPath;
        unresolvedPath = path.ToStringView();
        UnResolvePath(unresolvedPath);
        path = unresolvedPath;
    }

    bool VFS::IsWritable(StringView path) const {
        SR_TRACY_ZONE;
        std::shared_lock lock(m_mountsMutex);

        for (auto&& mount : m_mounts) {
            if (!mount.pBackend->WriteSupports()) {
                continue;
            }
            if (mount.pBackend->IsApplicable(path)) {
                if (mount.pBackend->GetType(path) != FSItemType::Undefined) {
                    return true;
                }
            }
        }

        return false;
    }

    void VFS::GetFilesInDirectory(Vector<Path>& files, StringView directory, bool recursive, bool relative) {
        SR_TRACY_ZONE;
        files.clear();
        Enumerate(directory, [&files, relative](const VFSEntry& entry) {
            if (entry.type == FSItemType::File) {
                files.emplace_back(relative ? entry.relativePath : entry.fullPath);
            }
        }, recursive);
    }
}
