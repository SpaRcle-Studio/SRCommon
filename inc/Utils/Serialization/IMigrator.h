//
// Created by Monika on 08.03.2025.
//

#ifndef SR_ENGINE_I_MIGRATOR_H
#define SR_ENGINE_I_MIGRATOR_H

#include <Utils/TypeTraits/SRClass.h>
#include <Utils/Types/RefObject.h>

namespace SR_UTILS_NS {
    class SerializationNode;

    /// @abstract
    class IMigrator : public SRClass, public SR_HTYPES_NS::RefObject<IMigrator> {
        using Super = SR_HTYPES_NS::RefObject<IMigrator>;
        SR_CLASS()
    public:
        IMigrator() { }

    public:
        SR_NODISCARD virtual MigrationResult Migrate(SR_UTILS_NS::SerializationNode& node) {
            SRHalt("Abstract method called!");
            return MigrationResult::MigrationResultMAX;
        }

    };

    /**
    Migrator example:

        class Migrator_SceneObject_from_20150200_to_20150301 final : public IMigrator {
            SR_CLASS()
        public:
            SR_NODISCARD MigrationResult Migrate(SR_UTILS_NS::SerializationNode& node) final;

        };
    */
}

#endif //SR_ENGINE_I_MIGRATOR_H
