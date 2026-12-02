//
// Created by Monika on 02.12.2026.
//

#ifndef SR_ENGINE_UTILS_REFLECTION_NATIVE_API_H
#define SR_ENGINE_UTILS_REFLECTION_NATIVE_API_H

#include <Utils/Reflection/ReflectedType.h>
#include <Utils/Types/Function.h>

namespace SR_UTILS_NS::Reflection {
    enum class NativeFunctionKind : uint8_t {
        /// метод типа-значения, pSelf - объект
        Method,
        /// pSelf - неинициализированная память под объект
        Constructor,
        /// свободная или статическая функция, pSelf не используется
        Function
    };

    enum class NativeOperator : uint8_t {
        None,
        Add, Subtract, Multiply, Divide, Modulo, Negate,
        AddAssign, SubtractAssign, MultiplyAssign, DivideAssign, ModuloAssign,
        Equals,
        /// возвращает int32: <0, 0, >0
        Compare,
        Index,
        ImplicitConversion, ExplicitConversion
    };

    struct NativeParameter {
        /// TypeInfo хранит тип без cv-квалификаторов и ссылки
        const TypeInfo* pTypeInfo = nullptr;
        const char* pName = nullptr;
        /// значение по умолчанию литералом C++, nullptr - нет
        const char* pDefault = nullptr;
        bool isReference = false;
        bool isConst = false;

        SR_NODISCARD bool IsOutput() const noexcept { return isReference && !isConst; }
    };

    /// Функция для скриптов, не требующая от типа наследования SRClass.
    /// Thunk: аргументы - адреса значений в нативном представлении; результат-значение конструируется
    /// в неинициализированной памяти pReturn, для результата-ссылки в pReturn пишется адрес.
    struct NativeFunction {
        typedef void(*Thunk)(void* pSelf, void* const* pArgs, void* pReturn);

        StringAtom moduleName;
        const char* pName = nullptr;
        /// для Function: пространство имен в скрипте; nullptr - глобальное или имя pOwner
        const char* pNamespace = nullptr;
        /// для Method и Constructor - тип self; для Function - тип, чье имя служит пространством имен
        const TypeInfo* pOwner = nullptr;
        NativeFunctionKind kind = NativeFunctionKind::Method;
        NativeOperator nativeOperator = NativeOperator::None;
        /// self - правый операнд бинарного оператора
        bool isReversed = false;
        bool isConst = false;
        const NativeParameter* pParams = nullptr;
        uint32_t paramsCount = 0;
        const TypeInfo* pReturnType = nullptr;
        bool returnsReference = false;
        bool returnIsConst = false;
        Thunk pThunk = nullptr;
    };

    SR_COMMON_DLL_API void RegisterNativeFunction(const NativeFunction& function);
    SR_COMMON_DLL_API void UnregisterNativeFunctions(StringAtom moduleName);
    SR_COMMON_DLL_API void ForEachNativeFunction(const SR_HTYPES_NS::Function<void(const NativeFunction&)>& callback);

    /// Ошибка вызова (неверный аргумент): бэкенд после возврата из thunk превращает ее в исключение скрипта.
    /// Сообщение должно жить статически. Функция все равно возвращает значение - пустое, без аллокаций:
    /// после исключения скрипт результат не использует и может не разрушать его.
    SR_COMMON_DLL_API void RaiseNativeError(const char* pMessage);
    SR_COMMON_DLL_API const char* ConsumeNativeError();

    template<typename T> NativeParameter MakeNativeParameter(const char* pName, const char* pDefault = nullptr) {
        return NativeParameter { TypeOf<T>(), pName, pDefault, std::is_reference_v<T>, std::is_const_v<std::remove_reference_t<T>> };
    }

    template<typename R> void SetNativeReturnType(NativeFunction& function) {
        if constexpr (std::is_void_v<R>) {
            function.pReturnType = nullptr;
            function.returnsReference = false;
            function.returnIsConst = false;
        }
        else {
            function.pReturnType = TypeOf<R>();
            function.returnsReference = std::is_reference_v<R>;
            function.returnIsConst = std::is_const_v<std::remove_reference_t<R>>;
        }
    }

    template<typename T> std::remove_reference_t<T>& NativeArgument(void* const* pArgs, uint32_t index) {
        return *static_cast<std::remove_reference_t<T>*>(pArgs[index]);
    }

    template<typename R, typename F> void ConstructNativeResult(void* pReturn, F&& function) {
        if constexpr (std::is_reference_v<R>) {
            *static_cast<const void**>(pReturn) = std::addressof(function());
        }
        else {
            new (pReturn) std::remove_cv_t<R>(function());
        }
    }
}

#endif //SR_ENGINE_UTILS_REFLECTION_NATIVE_API_H
