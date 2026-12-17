//
// Created by Monika on 30.08.2023.
//

#ifndef SR_ENGINE_HASH_MANAGER_H
#define SR_ENGINE_HASH_MANAGER_H

#include <Utils/Common/NonCopyable.h>
#include <Utils/Types/FlatHashMap.h>

namespace SR_UTILS_NS {
    class StringAtom;
    class IAllocator;

    struct StringHashInfo {
        StringView data;
        uint64_t hash = SR_UINT64_MAX;
    };

    /// Не можем наследоваться от Singleton
    class SR_COMMON_DLL_API HashManager : SR_UTILS_NS::NonCopyable {
        using Hash = uint64_t;
        using Storage = SR_HTYPES_NS::FlatHashMap<Hash, StringHashInfo*>;
    private:
        HashManager();
        ~HashManager() override;

    public:
        SR_MAYBE_UNUSED static HashManager& Instance();

    public:
        void Lock() const { m_mutex.lock(); }
        void Unlock() const { m_mutex.unlock(); }

        SR_NODISCARD StringView HashToString(Hash hash) const;
        SR_NODISCARD StringAtom HashToStringAtom(Hash hash) const;
        SR_NODISCARD bool Exists(Hash hash) const;

        SR_NODISCARD const Storage& GetStorage() const { return m_strings; }

        SR_NODISCARD StringHashInfo* GetOrAddInfo(const String& str);
        SR_NODISCARD StringHashInfo* GetOrAddInfo(StringView str);
        SR_NODISCARD StringHashInfo* GetOrAddInfo(std::string_view str);
        SR_NODISCARD StringHashInfo* GetOrAddInfo(const char* str);

        Hash AddHash(const std::string_view& str);
        Hash AddHash(const char* str);

    private:
        SR_NODISCARD StringHashInfo* Register(StringView str, Hash hash);

    private:
        Storage m_strings; /// NOLINT
        mutable std::recursive_mutex m_mutex;
        IAllocator* m_pStringAllocator = nullptr;
        IAllocator* m_pInfoAllocator = nullptr;

    };
}

#define SR_HASH_STR_REGISTER(x) (SR_UTILS_NS::HashManager::Instance().AddHash(x))
#define SR_HASH_TYPE_NAME_STR_REGISTER(x) (SR_UTILS_NS::HashManager::Instance().AddHash(SR_GET_TYPE_NAME(x)))
#define SR_HASH_TO_STR(x) SR_UTILS_NS::HashManager::Instance().HashToString(x)
#define SR_HASH_TO_STR_ATOM(x) SR_UTILS_NS::HashManager::Instance().HashToStringAtom(x)

#endif //SR_ENGINE_HASH_MANAGER_H
