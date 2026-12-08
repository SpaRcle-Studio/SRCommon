//
// Created by Monika on 05.08.2023.
//

#ifndef SR_ENGINE_FILEWATCHER_H
#define SR_ENGINE_FILEWATCHER_H

#include <Utils/Debug.h>
#include <Utils/FileSystem/Path.h>
#include <Utils/Common/Hashes.h>
#include <Utils/Common/SubscriptionHolder.h>
#include <Utils/Types/Function.h>
#include <Utils/Types/RefObject.h>

namespace SR_UTILS_NS {
    class ResourceManager;

    class SR_COMMON_DLL_API FileWatcher final : public SR_HTYPES_NS::RefObject<FileWatcher>, SR_UTILS_NS::NonCopyable {
        using CallBack = SR_HTYPES_NS::Function<void(FileWatcher* pWatcher)>;
        friend class ResourceManager;
    public:
        using Ptr = SR_HTYPES_NS::Ref<FileWatcher>;

    public:
        explicit FileWatcher(SR_UTILS_NS::Path path);
        ~FileWatcher();

    public:
        void SetCallBack(CallBack callBack);
        void SetName(String name);

        void Pause();
        void Resume();

        SR_NODISCARD String GetName() const noexcept;
        SR_NODISCARD const SR_UTILS_NS::Path& GetPath() const noexcept;

    private:
        void Subscribe();
        void Unsubscribe();

        void Signal(const SR_UTILS_NS::SubscriptionMessage& message);

    private:
        /// Сохранение через временный файл (большинство редакторов) - не изменение файла, а перенос поверх него
        Subscription m_modifiedSubscription;
        Subscription m_movedSubscription;
        Subscription m_addedSubscription;
        SR_UTILS_NS::Path m_path;
        CallBack m_callBack;
        String m_name;

    };
}

#endif //SR_ENGINE_FILEWATCHER_H
