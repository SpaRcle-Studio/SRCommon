//
// Created by Monika on 17.12.2026.
//

#include <Utils/Mods/ModResolver.h>
#include <Utils/Profile/TracyContext.h>

namespace SR_UTILS_NS {
    void ModResolver::Resolve(Vector<ModInfo>& mods) {
        SR_TRACY_ZONE;

        /// порядок обхода папок разный на разных системах, а из двух конфликтующих модов отбрасывается первый
        std::sort(mods.begin(), mods.end(), [](const ModInfo& left, const ModInfo& right) {
            return left.id < right.id;
        });

        Vector<uint32_t> order;
        bool isResolved = false;

        while (!isResolved) {
            while (RejectBroken(mods)) { }
            isResolved = Sort(mods, order);
        }

        for (uint32_t i = 0; i < mods.size(); ++i) {
            if (mods[i].state != ModState::Active) {
                order.emplace_back(i);
            }
        }

        Vector<ModInfo> sorted;
        sorted.reserve(mods.size());
        for (const uint32_t index : order) {
            sorted.emplace_back(mods[index]);
        }
        mods = std::move(sorted);
    }

    int32_t ModResolver::FindActive(const Vector<ModInfo>& mods, const String& id) {
        for (uint32_t i = 0; i < mods.size(); ++i) {
            if (mods[i].state == ModState::Active && mods[i].id == id) {
                return static_cast<int32_t>(i);
            }
        }
        return -1;
    }

    bool ModResolver::RejectBroken(Vector<ModInfo>& mods) {
        for (auto&& mod : mods) {
            if (mod.state != ModState::Active) {
                continue;
            }

            for (auto&& dependency : mod.dependencies) {
                const int32_t index = FindActive(mods, dependency.id);
                if (index < 0) {
                    if (dependency.isOptional) {
                        continue;
                    }
                    mod.error = "needs the mod \"{}\""_format(dependency.id);
                }
                else {
                    bool isValid = true;
                    const ModVersion& version = mods[index].version;
                    if (version.Satisfies(dependency.condition.ToStringView(), isValid)) {
                        continue;
                    }
                    mod.error = "needs the mod \"{}\" {}, found {}"_format(dependency.id, dependency.condition, version.ToString());
                }
                mod.state = ModState::Failed;
                return true;
            }

            for (auto&& conflict : mod.conflicts) {
                if (conflict != mod.id && FindActive(mods, conflict) >= 0) {
                    mod.error = "conflicts with the mod \"{}\""_format(conflict);
                    mod.state = ModState::Failed;
                    return true;
                }
            }
        }
        return false;
    }

    bool ModResolver::Sort(Vector<ModInfo>& mods, Vector<uint32_t>& order) {
        order.clear();
        Vector<bool> placed(mods.size(), false);

        auto&& isReady = [&mods, &placed](const ModInfo& mod) {
            for (auto&& dependency : mod.dependencies) {
                const int32_t index = FindActive(mods, dependency.id);
                if (index >= 0 && !placed[index]) {
                    return false;
                }
            }
            return true;
        };

        while (true) {
            int32_t next = -1;
            for (uint32_t i = 0; i < mods.size(); ++i) {
                if (mods[i].state != ModState::Active || placed[i] || !isReady(mods[i])) {
                    continue;
                }
                if (next < 0 || mods[i].priority < mods[next].priority) {
                    next = static_cast<int32_t>(i);
                }
            }

            if (next < 0) {
                break;
            }
            placed[next] = true;
            order.emplace_back(static_cast<uint32_t>(next));
        }

        bool isSorted = true;
        for (uint32_t i = 0; i < mods.size(); ++i) {
            if (mods[i].state == ModState::Active && !placed[i]) {
                mods[i].state = ModState::Failed;
                mods[i].error = "cyclic dependency";
                isSorted = false;
            }
        }
        return isSorted;
    }
}
