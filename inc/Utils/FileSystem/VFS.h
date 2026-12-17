//
// Created by Monika on 02.03.2026.
//

#ifndef SR_ENGINE_COMMON_VFS_H
#define SR_ENGINE_COMMON_VFS_H

#include <Utils/FileSystem/File.h>
#include <Utils/Common/Singleton.h>
#include <Utils/Types/RefObject.h>
#include <Utils/Types/SortedVector.h>

#ifdef ReplaceFile
    #undef ReplaceFile
#endif

namespace SR_UTILS_NS {
    class IVFSBackend;
    struct VFSEntry;

    struct SR_COMMON_DLL_API VFSMount {
        IVFSBackend* pBackend = nullptr;
        int32_t priority = 0;
        bool permanent = false;
        bool overlay = false;
    };

    /// Файл одной точки монтирования (VFS::ReadLayers)
    struct SR_COMMON_DLL_API VFSLayerFile {
        /// Точки монтирования нумеруются от младшей к старшей
        uint32_t layer = 0;
        String path;
        /// Откуда файл на самом деле, для сообщений об ошибках
        String source;
        String data;
    };

    /// @noCopyable @noMovable
    class SR_COMMON_DLL_API VFS : public Singleton<VFS>, public SRClass {
        SR_REGISTER_SINGLETON(VFS);
        SR_CLASS()
    public:
        SR_NODISCARD bool IsExists(StringView path) const;
        SR_NODISCARD bool IsWritable(StringView path) const;
        SR_NODISCARD bool IsFileExists(StringView path) const;
        SR_NODISCARD bool IsFolderExists(StringView path) const;
        SR_NODISCARD File OpenFile(StringView path, FileMode mode);
        SR_NODISCARD File OpenFile(const String& path, FileMode mode);
        SR_NODISCARD File OpenFile(const Path& path, FileMode mode);
        SR_NODISCARD bool HaveMount(StringView virtualPath) const;

        void CloseFile(PassKey<FileImpl>, FileImpl* pImpl);
        void RegisterHandle(PassKey<File>, FileImpl* pImpl);
        void Delete(StringView path);
        bool Copy(StringView from, StringView to);
        bool WriteFileAtomic(StringView path, StringView data);
        bool ReplaceFile(StringView source, StringView destination);

        bool ResolvePath(String& path, FileMode mode, bool reportError = true) const;

        /// @method
        bool ResolvePath(Path& path, FileMode mode, bool reportError = true) const;
        /// Все существующие физические пути виртуального пути, от старшей точки монтирования к младшей
        /// (ResolvePath возвращает только первый)
        void ForEachResolvedPath(StringView path, FileMode mode, const SR_HTYPES_NS::Function<void(const String&)>& callback) const;

        void UnResolvePath(String& path) const;

        /// @method
        void UnResolvePath(Path& path) const;

        bool CreateDirectories(StringView path) const;

        void DeInitialize();
        bool IsSingletonCanBeDestroyed() const override;

        /// @method @evaluate
        void GetFilesInDirectory(Vector<Path>& files, StringView directory, bool recursive, bool relative);

        void Enumerate(StringView directory, const SR_HTYPES_NS::Function<void(const VFSEntry&)>& callback, bool recursive, bool withOverlays = true) const;

        /// Файл path или все файлы папки path из каждой точки монтирования, от младшей к старшей: обычное чтение видит
        /// только старший
        void ReadLayers(StringView path, Vector<VFSLayerFile>& files) const;

        void Mount(StringView virtualPath, IVFSBackend* pBackend, int32_t priority, bool permanent = false);
        /// Точка, которая дополняет основные (мод). Правка файла пишется туда, где он лежит, а новый файл - сюда, только если
        /// его папки нет в основной точке
        void MountOverlay(StringView virtualPath, IVFSBackend* pBackend, int32_t priority);
        void Unmount(IVFSBackend* pBackend);

        void UnmountAll();

        /// Старшая из основных точек монтирования, где есть path; nullptr - такой нет
        SR_NODISCARD IVFSBackend* FindBackend(StringView path) const;

        /// Содержимое папки не попадает в перечисление родительских папок, но доступно по прямому пути
        void Hide(StringView folder);
        SR_NODISCARD bool IsHidden(StringView path) const;

    private:
        void AddMount(StringView virtualPath, const VFSMount& mount);

        /// Куда писать path; nullptr - некуда. Вызывать под m_mountsMutex
        SR_NODISCARD IVFSBackend* FindWriteBackend(StringView path) const;
        SR_NODISCARD bool IsHiddenInternal(StringView path) const;

    private:
        mutable std::shared_mutex m_mountsMutex;
        Vector<VFSMount> m_mounts;
        Vector<String> m_hiddenFolders;
        SR_UTILS_NS::SortedVector<FileImpl*> m_handles;

    };
}

#endif //SR_ENGINE_COMMON_VIRTUAL_FS_H
