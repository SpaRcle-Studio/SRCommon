//
// Created by Monika on 02.12.2026.
//

#ifndef SR_ENGINE_UTILS_TYPES_STRING_SCRIPT_API_H
#define SR_ENGINE_UTILS_TYPES_STRING_SCRIPT_API_H

#include <Utils/Types/String.h>
#include <Utils/Types/Vector.h>
#include <Utils/FileSystem/Path.h>

/// Методы строк для скриптов. Позиции и длины - в байтах UTF-8 и в скрипте имеют тип uint,
/// "не найдено" у поиска - -1; выход за границы - исключение скрипта.
namespace SR_UTILS_NS::StringScriptApi {
    /// @scriptExtend(length) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API uint32_t Length(StringView self);
    /// @scriptExtend(size) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API uint32_t Size(StringView self);
    /// @scriptExtend(empty) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API bool IsEmpty(StringView self);

    /// @scriptExtend(byteAt) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API uint32_t ByteAt(StringView self, uint32_t index);
    /// @scriptExtend @scriptOperator(Index) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API uint32_t Index(StringView self, uint32_t index);

    /// count по умолчанию - до конца строки
    /// @scriptExtend(substring) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API String Substring(StringView self, uint32_t begin, uint32_t count = 4294967295u);
    /// @scriptExtend(substr) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API String Substr(StringView self, uint32_t begin, uint32_t count = 4294967295u);

    /// @scriptExtend(graphemeCount) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API uint32_t GraphemeCount(StringView self);
    /// Байтовые смещения начал графем, за один проход: число графем префикса длины n - количество начал меньше n
    /// @scriptExtend @scriptOwners(String, StringView)
    SR_COMMON_DLL_API Vector<uint32_t> GraphemeStarts(StringView self);

    /// FNV-1a 64 по байтам UTF-8: не зависит от платформы и запуска, годится для сохранений
    /// @scriptExtend @scriptOwners(String, StringView)
    SR_COMMON_DLL_API uint64_t Fnv1a64(StringView self);

    /// @scriptExtend(starts_with) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API bool StartsWith(StringView self, StringView prefix);
    /// @scriptExtend(ends_with) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API bool EndsWith(StringView self, StringView suffix);
    /// @scriptExtend(contains) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API bool Contains(StringView self, StringView text);
    /// @scriptExtend(find) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API int64_t Find(StringView self, StringView text, uint32_t begin = 0);
    /// begin по умолчанию - с конца строки
    /// @scriptExtend(find_last_of) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API int64_t FindLastOf(StringView self, StringView characters, uint32_t begin = 4294967295u);

    /// @scriptExtend @scriptOperator(Compare) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API int32_t Compare(StringView self, StringView other);
    /// @scriptExtend @scriptOperator(Equals) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API bool Equals(StringView self, const String& other);
    /// @scriptExtend @scriptOperator(Equals) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API bool Equals(StringView self, StringView other);

    /// @scriptExtend @scriptOperator(Add) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API String Add(StringView self, const String& other);
    /// @scriptExtend @scriptOperator(Add) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API String Add(StringView self, StringView other);
    /// @scriptExtend @scriptOperator(Add) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API String Add(StringView self, int64_t value);
    /// @scriptExtend @scriptOperator(Add) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API String Add(StringView self, float_t value);
    /// @scriptExtend @scriptOperator(Add) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API String Add(StringView self, double_t value);
    /// число слева: 5 + " items"
    /// @scriptExtend @scriptOperator(Add, Reversed) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API String AddReversed(StringView self, int64_t value);
    /// @scriptExtend @scriptOperator(Add, Reversed) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API String AddReversed(StringView self, float_t value);
    /// @scriptExtend @scriptOperator(Add, Reversed) @scriptOwners(String, StringView)
    SR_COMMON_DLL_API String AddReversed(StringView self, double_t value);

    /// @scriptExtend @scriptOwners(String, StringView)
    SR_COMMON_DLL_API String Trim(StringView self);
    /// @scriptExtend @scriptOwners(String, StringView)
    SR_COMMON_DLL_API String TrimStart(StringView self);
    /// @scriptExtend @scriptOwners(String, StringView)
    SR_COMMON_DLL_API String TrimEnd(StringView self);
    /// ASCII: остальные символы UTF-8 не меняются
    /// @scriptExtend @scriptOwners(String, StringView)
    SR_COMMON_DLL_API String ToLower(StringView self);
    /// @scriptExtend @scriptOwners(String, StringView)
    SR_COMMON_DLL_API String ToUpper(StringView self);
    /// @scriptExtend @scriptOwners(String, StringView)
    SR_COMMON_DLL_API String Replace(StringView self, StringView from, StringView to);

    /// Пустые части сохраняются: "a,,b" -> "a", "", "b"
    /// @scriptExtend @scriptOwners(String, StringView)
    SR_COMMON_DLL_API Vector<String> Split(StringView self, StringView separator);
    /// Части между пробельными символами, пустых нет
    /// @scriptExtend @scriptOwners(String, StringView)
    SR_COMMON_DLL_API Vector<String> SplitWords(StringView self);

    /// Вся строка - десятичное число: знак, цифры, дробная часть, экспонента; пробелы не допускаются
    /// @scriptExtend @scriptOwners(String, StringView)
    SR_COMMON_DLL_API bool IsNumber(StringView self);
    /// @scriptExtend @scriptOwners(String, StringView)
    SR_COMMON_DLL_API bool IsInteger(StringView self);
    /// fallback - если строка не число
    /// @scriptExtend @scriptOwners(String, StringView)
    SR_COMMON_DLL_API int64_t ToInt(StringView self, int64_t fallback = 0);
    /// @scriptExtend @scriptOwners(String, StringView)
    SR_COMMON_DLL_API float_t ToFloat(StringView self, float_t fallback = 0.0f);
    /// @scriptExtend @scriptOwners(String, StringView)
    SR_COMMON_DLL_API double_t ToDouble(StringView self, double_t fallback = 0.0);

    /// Число с фиксированным количеством знаков после точки
    /// @script @scriptNamespace(String)
    SR_COMMON_DLL_API String FromFloat(double_t value, uint32_t precision);
    /// @script @scriptNamespace(String)
    SR_COMMON_DLL_API String Join(const Vector<String>& parts, StringView separator);
    /// Шестнадцатеричная запись в нижнем регистре, дополненная нулями слева до width цифр
    /// @script @scriptNamespace(String)
    SR_COMMON_DLL_API String ToHex(uint64_t value, uint32_t width = 16);

    /// Дописывает текст без разделителя, в отличие от Path::Concat
    /// @scriptExtend @scriptOperator(Add)
    SR_COMMON_DLL_API Path Append(const Path& self, const String& suffix);
}

#endif //SR_ENGINE_UTILS_TYPES_STRING_SCRIPT_API_H
