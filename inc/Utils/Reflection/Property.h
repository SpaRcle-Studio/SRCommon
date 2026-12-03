//
// Created by Monika on 21.01.2025.
//

#if !defined(SR_ENGINE_UTILS_REFLECTION_PROPERTY_H) && defined(SR_ENGINE_COMMON_PCH_FOR_BASE_CODE)
#define SR_ENGINE_UTILS_REFLECTION_PROPERTY_H

#include <Utils/Common/StringAtomLiterals.h>
#include <Utils/TypeTraits/TypeTraits.h>
#include <Utils/TypeTraits/SRClass.h>
#include <Utils/Types/RawPointerHolder.h>
#include <Utils/Types/RefObject.h>
#include <Utils/Types/ArrayVector.h>
#include <Utils/Types/Function.h>
#include <Utils/Types/Pair.h>
#include <Utils/Reflection/Value.h>

namespace SR_UTILS_NS::Reflection {
    template<typename T>
    constexpr bool ContainsSRClassV = IsSRClassV<InnerTypeT<T>>;

    class SR_COMMON_DLL_API EditorPropertyParams {
    public:
        using EnumFilterFn = bool(*)(SR_UTILS_NS::SRClass* pClass, SR_UTILS_NS::StringAtom enumValue);
        using RangeType = Pair<float_t, float_t>;

        EditorPropertyParams() = default;

        EditorPropertyParams& SetEnumFilter(EnumFilterFn filter) noexcept { m_enumFilter = filter; return *this; }
        EditorPropertyParams& SetRange(float_t min, float_t max) noexcept {
            m_range = RangeType(min, max);
            m_hasRange = true;
            return *this;
        }
        EditorPropertyParams& SetNoHeader() noexcept { m_noHeader = true; return *this; }
        EditorPropertyParams& SetNotNull() noexcept { m_notNull = true; return *this; }
        EditorPropertyParams& SetDontInitNull() noexcept { m_dontInitNull = true; return *this; }
        EditorPropertyParams& SetDebugOnly() noexcept { m_debugOnly = true; return *this; }
        EditorPropertyParams& SetTooltip(const StringAtom& tooltip) noexcept { m_tooltip = tooltip; return *this; }
        EditorPropertyParams& SetInspector(const StringAtom& inspector) noexcept { m_inspector = inspector; return *this; }
        EditorPropertyParams& SetGroup(const StringAtom& group) noexcept { m_group = group; return *this; }
        EditorPropertyParams& SetDragSpeed(float_t speed) noexcept { m_dragSpeed = speed; return *this; }
        EditorPropertyParams& SetCustomArg(const StringAtom& name, std::string_view value) noexcept {
            for (auto&& arg : m_customArgs) {
                if (arg.name == name) {
                    arg.value = value;
                    return *this;
                }
            }
            m_customArgs.emplace_back(CustomArg{ name, value });
            return *this;
        }

        SR_NODISCARD EnumFilterFn GetEnumFilter() const noexcept { return m_enumFilter; }
        SR_NODISCARD bool HasRange() const noexcept { return m_hasRange; }
        SR_NODISCARD const RangeType& GetRange() const noexcept { return m_range; }
        SR_NODISCARD StringAtom GetTooltip() const noexcept { return m_tooltip; }
        SR_NODISCARD StringAtom GetGroup() const noexcept { return m_group; }
        SR_NODISCARD float_t GetDragSpeed() const noexcept { return m_dragSpeed; }
        SR_NODISCARD float_t GetEditorWidth() const noexcept { return m_editorWidth; }
        SR_NODISCARD StringAtom GetInspector() const noexcept { return m_inspector; }
        SR_NODISCARD bool IsNoHeader() const noexcept { return m_noHeader; }
        SR_NODISCARD bool IsNotNull() const noexcept { return m_notNull; }
        SR_NODISCARD bool IsDontInitNull() const noexcept { return m_dontInitNull; }
        SR_NODISCARD bool IsDebugOnly() const noexcept { return m_debugOnly; }

        SR_NODISCARD std::string_view GetCustomArg(const StringAtom& name) const noexcept {
            for (auto&& arg : m_customArgs) {
                if (arg.name == name) {
                    return arg.value;
                }
            }
            return {};
        }

    private:
        struct CustomArg {
            StringAtom name;
            std::string_view value;
        };

        EnumFilterFn m_enumFilter = nullptr;
        SR_UTILS_NS::StringAtom m_tooltip;
        SR_UTILS_NS::StringAtom m_inspector;
        SR_UTILS_NS::StringAtom m_group;
        float_t m_editorWidth = 0.f;
        float_t m_dragSpeed = 1.f;
        RangeType m_range = RangeType(0.f, 0.f);
        bool m_hasRange = false;
        bool m_noHeader     : 2 = false;
        bool m_notNull      : 2 = false;
        bool m_dontInitNull : 2 = false;
        bool m_debugOnly    : 2 = false;
        Vector<CustomArg> m_customArgs;

    };

    /// Тег свойства: "@replicated", "@repNotify(OnChanged)" в C++ (кодоген) или "[replicated, repNotify(OnChanged)]"
    /// в скриптах. Что тег значит, знает система, которая его читает (PropertyTags.h)
    struct PropertyTag {
        StringAtom name;
        String argument;
    };

    class SR_COMMON_DLL_API Property {
        using SetCallbackFn = void(*)(SRClass* pOwner, const Value& value);
        using GetCallbackFn = Value(*)(SRClass* pOwner);
        using ChangeCallbackFn = void(*)(SRClass* pOwner);
        using PropertyActiveCallbackFn = bool(*)(SRClass* pOwner);
    public:
        Property();

        SR_NODISCARD Value Get(SRClass* pOwner) const noexcept;
        /// Ссылка на поле без создания Value. Пустая, если у свойства нет адреса: геттер возвращает значение или свойство динамическое
        SR_NODISCARD ValueRef GetRef(SRClass* pOwner) const noexcept;
        void Set(SRClass* pOwner, const Value& value) const noexcept {
            if (m_dynamicSetter) { m_dynamicSetter(pOwner, value); }
            else { m_setCallback(pOwner, value); }
        }

        void OnChanged(SRClass* pOwner) const noexcept {
            if (m_onChangeCallback) {
                m_onChangeCallback(pOwner);
            }
        }

        SR_NODISCARD StringAtom GetName() const noexcept { return m_name; }
        SR_NODISCARD StringAtom GetDisplayName() const noexcept;
        SR_NODISCARD StringAtom GetSerializeName() const noexcept;
        SR_NODISCARD PropertyPublicity GetPublicity() const noexcept { return m_publicity; }
        SR_NODISCARD const Value& GetDefaultValue() const noexcept;
        SR_NODISCARD const Value& GetResetValue() const noexcept;
        SR_NODISCARD const TypeInfo& GetTypeInfo() const noexcept;
        SR_NODISCARD const EditorPropertyParams& GetEditorParams() const noexcept { return m_editorParams; }
        SR_NODISCARD bool HasExplicitSetter() const noexcept { return m_hasExplicitSetter; }
        SR_NODISCARD bool HasChangeCallback() const noexcept { return m_onChangeCallback != nullptr; }
        SR_NODISCARD int32_t GetByteOffset() const noexcept { return m_byteOffset; }
        SR_NODISCARD bool IsReturnsConstReference() const noexcept { return m_returnsReference && m_returnIsConst; }
        SR_NODISCARD bool IsReturnsReference() const noexcept { return m_returnsReference; }
        SR_NODISCARD bool IsDontScript() const noexcept { return m_dontScript; }

        SR_NODISCARD bool IsActive(SRClass& owner) const noexcept {
            if (m_propertyActiveCallback) {
                return m_propertyActiveCallback(&owner);
            }
            return true;
        }

        SR_NODISCARD bool IsHidden(SRClass& owner) const noexcept {
            if (!IsActive(owner)) {
                return true;
            }
            return m_publicity == PropertyPublicity::Hidden || m_publicity == PropertyPublicity::HiddenReadOnly;
        }

        SR_NODISCARD bool IsReadOnly() const noexcept {
            return m_publicity == PropertyPublicity::ReadOnly || m_publicity == PropertyPublicity::HiddenReadOnly;
        }

        Property& SetName(const StringAtom& name) noexcept { m_name = name; return *this; }
        Property& SetSerializeName(const StringAtom& serializeName) noexcept { m_serializeName = serializeName; return *this; }
        Property& SetPublicity(PropertyPublicity publicity) noexcept { m_publicity = publicity; return *this; }
        Property& SetSetter(SetCallbackFn callback) noexcept { m_setCallback = callback; return *this; }
        Property& SetGetter(GetCallbackFn callback) noexcept { m_getCallback = callback; return *this; }
        Property& SetRefGetter(ValueRef(*callback)(SRClass* pOwner)) noexcept { m_getRefCallback = callback; return *this; }
        Property& SetTypeInfo(const TypeInfo* pTypeInfo) noexcept { m_pTypeInfo = pTypeInfo; return *this; }
        Property& SetDynamicGetter(const SR_HTYPES_NS::Function<Value(SRClass*)>& callback);
        Property& SetDynamicSetter(const SR_HTYPES_NS::Function<void(SRClass*, const Value&)>& callback) { m_dynamicSetter = callback; return *this; }
        Property& SetDefaultValue(Value&& value) noexcept;
        Property& SetChangeCallback(ChangeCallbackFn callback) noexcept { m_onChangeCallback = callback; return *this; }
        Property& SetResetValue(Value&& value) noexcept;
        Property& SetEditorParams(const EditorPropertyParams& params) noexcept { m_editorParams = params; return *this; }
        Property& SetPropertyCondition(PropertyActiveCallbackFn callback) noexcept { m_propertyActiveCallback = callback; return *this; }
        Property& SetHasExplicitSetter(bool hasExplicitSetter) noexcept { m_hasExplicitSetter = hasExplicitSetter; return *this; }
        Property& SetByteOffset(int32_t offset) noexcept {
            m_byteOffset = offset;
            return *this;
        }
        Property& SetReturnReference(bool isReference, bool isConst) noexcept {
            m_returnsReference = isReference;
            m_returnIsConst = isConst;
            return *this;
        }
        Property& SetDontScript(bool dontScript) noexcept { m_dontScript = dontScript; return *this; }
        Property& SetDisplayName(const StringAtom& displayName) noexcept { m_displayName = displayName; return *this; }
        Property& AddTag(const StringAtom& name, StringView argument = StringView()) {
            m_tags.emplace_back(PropertyTag { name, String(argument) });
            return *this;
        }

        SR_NODISCARD const Vector<PropertyTag>& GetTags() const noexcept { return m_tags; }
        SR_NODISCARD bool HasTag(const StringAtom& name) const noexcept { return FindTag(name) != nullptr; }
        SR_NODISCARD const PropertyTag* FindTag(const StringAtom& name) const noexcept {
            for (auto&& tag : m_tags) {
                if (tag.name == name) {
                    return &tag;
                }
            }
            return nullptr;
        }

    private:
        EditorPropertyParams m_editorParams;
        Vector<PropertyTag> m_tags;
        mutable RawPointerHolder<Reflection::Value> m_defaultValue;
        mutable RawPointerHolder<Reflection::Value> m_resetValue;
        StringAtom m_name;
        StringAtom m_serializeName;
        mutable StringAtom m_displayName;
        PropertyPublicity m_publicity = PropertyPublicity::Public;
        SetCallbackFn m_setCallback = nullptr;
        GetCallbackFn m_getCallback = nullptr;
        ValueRef(*m_getRefCallback)(SRClass* pOwner) = nullptr;
        /// nullptr - тип берётся из значения по умолчанию
        const TypeInfo* m_pTypeInfo = nullptr;
        SR_HTYPES_NS::Function<Value(SRClass*)> m_dynamicGetter;
        SR_HTYPES_NS::Function<void(SRClass*, const Value&)> m_dynamicSetter;
        ChangeCallbackFn m_onChangeCallback = nullptr;
        PropertyActiveCallbackFn m_propertyActiveCallback = nullptr;
        bool m_hasExplicitSetter : 4 = false;
        bool m_dontScript : 4 = false;
        int32_t m_byteOffset = INT32_MIN;
        bool m_returnsReference = false;
        bool m_returnIsConst = false;
    };

    SR_COMMON_DLL_API std::string_view MakeSerializePropertyName(std::string_view name);
    SR_COMMON_DLL_API SR_UTILS_NS::StringAtom MakeDisplayName(SR_UTILS_NS::StringAtom name);
}

#endif //SR_ENGINE_UTILS_REFLECTION_PROPERTY_H
