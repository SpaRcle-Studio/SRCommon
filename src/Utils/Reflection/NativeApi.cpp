//
// Created by Monika on 02.12.2026.
//

#include <Utils/Reflection/NativeApi.h>
#include <Utils/Types/Vector.h>

namespace SR_UTILS_NS::Reflection {
    struct NativeFunctionRegistry {
        std::mutex mutex;
        Vector<NativeFunction> functions;
    };

    NativeFunctionRegistry& GetNativeFunctionRegistry() {
        /// намеренно не уничтожается: модули снимают регистрацию вплоть до статических деструкторов
        static NativeFunctionRegistry* pRegistry = new NativeFunctionRegistry();
        return *pRegistry;
    }

    void RegisterNativeFunction(const NativeFunction& function) {
        if (!function.pThunk || !function.pName) {
            SRHalt("RegisterNativeFunction() : invalid native function!");
            return;
        }

        auto&& registry = GetNativeFunctionRegistry();
        std::lock_guard lock(registry.mutex);
        registry.functions.emplace_back(function);
    }

    void UnregisterNativeFunctions(StringAtom moduleName) {
        auto&& registry = GetNativeFunctionRegistry();
        std::lock_guard lock(registry.mutex);

        for (SizeType i = 0; i < registry.functions.size();) {
            if (registry.functions[i].moduleName == moduleName) {
                registry.functions.erase(registry.functions.begin() + i);
            }
            else {
                ++i;
            }
        }
    }

    void ForEachNativeFunction(const SR_HTYPES_NS::Function<void(const NativeFunction&)>& callback) {
        auto&& registry = GetNativeFunctionRegistry();
        std::lock_guard lock(registry.mutex);

        for (auto&& function : registry.functions) {
            callback(function);
        }
    }

    static thread_local const char* g_pNativeError = nullptr;

    void RaiseNativeError(const char* pMessage) {
        g_pNativeError = pMessage;
    }

    const char* ConsumeNativeError() {
        const char* pMessage = g_pNativeError;
        g_pNativeError = nullptr;
        return pMessage;
    }
}
