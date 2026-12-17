//
// Created by Monika on 17.12.2026.
//

#include <Utils/Mods/ModInfo.h>
#include <Utils/Serialization/JsonValue.h>

namespace SR_UTILS_NS {
    bool ModVersion::Parse(StringView text, ModVersion& version) {
        uint32_t parts[3] = { 0, 0, 0 };
        uint32_t part = 0;
        bool hasDigit = false;

        for (const char symbol : text) {
            if (symbol == '.') {
                if (!hasDigit || ++part >= 3) {
                    return false;
                }
                hasDigit = false;
            }
            else if (symbol >= '0' && symbol <= '9' && parts[part] < 100000000) {
                parts[part] = parts[part] * 10 + static_cast<uint32_t>(symbol - '0');
                hasDigit = true;
            }
            else {
                return false;
            }
        }

        if (!hasDigit) {
            return false;
        }

        version.major = parts[0];
        version.minor = parts[1];
        version.patch = parts[2];
        return true;
    }

    int32_t ModVersion::Compare(const ModVersion& other) const noexcept {
        if (major != other.major) {
            return major < other.major ? -1 : 1;
        }
        if (minor != other.minor) {
            return minor < other.minor ? -1 : 1;
        }
        if (patch != other.patch) {
            return patch < other.patch ? -1 : 1;
        }
        return 0;
    }

    String ModVersion::ToString() const {
        return "{}.{}.{}"_format(major, minor, patch);
    }

    bool ModVersion::Satisfies(StringView condition, bool& isValid) const {
        isValid = true;
        bool isSatisfied = true;

        while (!condition.empty()) {
            if (condition.front() == ' ') {
                condition.remove_prefix(1);
                continue;
            }

            const SizeType space = condition.find(' ');
            const SizeType size = space == StringView::npos ? condition.size() : space;
            StringView term = condition.substr(0, size);
            condition.remove_prefix(size);

            if (term == StringView("*")) {
                continue;
            }

            const bool isLess = term.starts_with("<");
            const bool isGreater = term.starts_with(">");
            if (isLess || isGreater) {
                term.remove_prefix(1);
            }
            const bool isEqual = term.starts_with("=") || (!isLess && !isGreater);
            if (term.starts_with("=")) {
                term.remove_prefix(1);
            }

            ModVersion required;
            if (!Parse(term, required)) {
                isValid = false;
                return false;
            }

            const int32_t result = Compare(required);
            isSatisfied = isSatisfied && ((isEqual && result == 0) || (isLess && result < 0) || (isGreater && result > 0));
        }

        return isSatisfied;
    }

    bool ModInfo::Load(const JsonValueView& manifest) {
        auto&& getString = [&manifest](StringView key) {
            return manifest.Contains(key) ? String(manifest[key].GetString()) : String();
        };

        id = getString("id");
        name = getString("name");
        description = getString("description");

        if (id.empty()) {
            error = "no \"id\" in mod.json";
            return false;
        }
        for (const char symbol : id) {
            if ((symbol < 'a' || symbol > 'z') && (symbol < '0' || symbol > '9') && symbol != '_' && symbol != '-') {
                error = "\"id\" may contain only a-z, 0-9, '_' and '-'";
                return false;
            }
        }
        if (name.empty()) {
            name = id;
        }
        if (!ModVersion::Parse(getString("version").ToStringView(), version)) {
            error = "\"version\" must look like 1.2.3";
            return false;
        }
        if (manifest.Contains("priority") && manifest["priority"].GetKind() == JsonValueKind::Integer) {
            defaultPriority = static_cast<int32_t>(manifest["priority"].GetInt());
            priority = defaultPriority;
        }

        for (const bool isOptional : { false, true }) {
            const StringView key = isOptional ? StringView("optionalDependencies") : StringView("dependencies");
            if (!manifest.Contains(key)) {
                continue;
            }

            const JsonValueView list = manifest[key];
            if (list.GetKind() != JsonValueKind::Object) {
                error = "\"{}\" must be an object: mod id - version condition"_format(key);
                return false;
            }

            for (auto it = list.begin(); it != list.end(); ++it) {
                ModDependency& dependency = dependencies.emplace_back();
                dependency.id = it.key();
                dependency.condition = (*it).GetString();
                dependency.isOptional = isOptional;

                bool isValid = false;
                SR_MAYBE_UNUSED_VAR ModVersion().Satisfies(dependency.condition.ToStringView(), isValid);
                if (!isValid) {
                    error = "wrong version condition \"{}\" of the dependency \"{}\""_format(dependency.condition, dependency.id);
                    return false;
                }
            }
        }

        if (manifest.Contains("conflicts")) {
            for (auto&& entry : manifest["conflicts"]) {
                conflicts.emplace_back(entry.GetString());
            }
        }
        return true;
    }
}
