//
// Created by Monika on 08.08.2026.
//

#ifndef SR_ENGINE_COMMON_FLUX_OPCODE_H
#define SR_ENGINE_COMMON_FLUX_OPCODE_H

#include <Utils/stdInclude.h>

namespace SR_FLUX_NS {
    enum class FluxOpcode : uint8_t {
        Unknown,

        Copy,
        Move,
        Swap,
        Ref,

        /// приведение типа: dst = FluxUtils::Cast(src, callable.object).
        /// Успешность приведения кладётся в результирующий регистр, поэтому за инструкцией
        /// может следовать br
        Cast,

        /// доступ к свойству объекта: dst = ссылка на свойство callable.function объекта src.
        /// Приёмник ссылается на данные объекта, поэтому регистр объекта обязан оставаться
        /// нетронутым, пока жива ссылка
        Property,

        /// запись свойства объекта: свойство callable.function объекта operands[0] получает
        /// значение operands[1]. Запись идёт через сеттер свойства, после чего вызывается
        /// его обработчик изменения - так же, как при правке в редакторе
        SetProperty,

        Call,

        Push,
        Pop,

        Jump,
        Branch,

        /// ветвление исполнения: каждый операнд является меткой, с которой начнётся новое
        /// исполнение с копией текущего состояния. Родитель продолжает со следующей инструкции
        Fork,

        /// вызов функции графа: операнд - метка входа. Адрес возврата кладётся в стек вызовов, тело
        /// исполняется в новом кадре регистров, ret возвращает кадр вызывающего. Аргументы и результаты
        /// передаются через стек значений, поэтому регистры вызывающего инструкция не меняет
        CallLabel,

        Return,
    };

    struct OpcodeMapping {
        StringView name;
        FluxOpcode opcode;
    };

    static constexpr OpcodeMapping OPCODE_MAPPINGS[] = {
        { "cp", FluxOpcode::Copy },
        { "mv", FluxOpcode::Move },
        { "swap", FluxOpcode::Swap },
        { "ref", FluxOpcode::Ref },
        { "cast", FluxOpcode::Cast },
        { "prop", FluxOpcode::Property },
        { "setprop", FluxOpcode::SetProperty },
        { "call", FluxOpcode::Call },
        { "ret", FluxOpcode::Return },
        { "jmp", FluxOpcode::Jump },
        { "br", FluxOpcode::Branch },
        { "fork", FluxOpcode::Fork },
        { "callfn", FluxOpcode::CallLabel },
        { "push", FluxOpcode::Push },
        { "pop", FluxOpcode::Pop },
    };
}

#endif //SR_ENGINE_COMMON_FLUX_OPCODE_H
