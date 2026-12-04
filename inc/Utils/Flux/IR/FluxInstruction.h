//
// Created by Monika on 08.08.2026.
//

#ifndef SR_ENGINE_COMMON_FLUX_INSTRUCTION_H
#define SR_ENGINE_COMMON_FLUX_INSTRUCTION_H

#include <Utils/Flux/IR/FluxOpcode.h>

namespace SR_UTILS_NS::Reflection {
    class Method;
}

namespace SR_FLUX_NS {
    struct SR_COMMON_DLL_API FluxCallable {
        StringAtom object;
        StringAtom function;

        SR_NODISCARD const Reflection::Method* FindMethodMeta() const;
    };

    using FluxRegisterId = uint32_t;
    using FluxInstructionId = uint32_t;

    struct FluxInstruction {
        FluxOpcode opcode = FluxOpcode::Unknown;
        Vector<FluxRegisterId> operands;
        FluxCallable callable;
        /// id узла уникален только в своём графе, поэтому узел задаёт пара (debugGraph, debugId).
        /// debugGraph: 0 - граф событий, иначе индекс функции графа + 1. В текст IR не входит
        uint32_t debugId = 0;
        uint32_t debugGraph = 0;
    };
}

#endif //SR_ENGINE_COMMON_FLUX_INSTRUCTION_H
