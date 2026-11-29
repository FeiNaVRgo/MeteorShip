#ifndef METEORSHIP_REFLECTION_H
#define METEORSHIP_REFLECTION_H

// Small helpers on top of C++26 static reflection (<meta>, -freflection) that more than
// one part of the game needs: names in snake_case, and enums to and from those names.
// JSON files, Lua and the save state all spell enumerators the same way:
//   FormationType::BiDirectional  <->  "bi_directional"

#include <meta>

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>

namespace ms::utility {
    // "BiDirectional" -> "bi_directional", "maxHP" -> "max_hp", "deltaTime" -> "delta_time"
    constexpr std::string toSnakeCase(const std::string_view name) {
        const auto upper = [](const char c) { return c >= 'A' && c <= 'Z'; };
        const auto lower = [](const char c) { return c >= 'a' && c <= 'z'; };
        const auto digit = [](const char c) { return c >= '0' && c <= '9'; };
        std::string result;
        result.reserve(name.size() + 4);
        for (std::size_t i = 0; i < name.size(); ++i) {
            const char c = name[i];
            const bool afterLowerOrDigit = i > 0 && (lower(name[i - 1]) || digit(name[i - 1]));
            // "HTTPServer": the S starts a new word
            const bool acronymEnds = i > 0 && i + 1 < name.size() && upper(name[i - 1]) && lower(name[i + 1]);
            if (upper(c) && (afterLowerOrDigit || acronymEnds)) result.push_back('_');
            result.push_back(upper(c) ? static_cast<char>(c - 'A' + 'a') : c);
        }
        return result;
    }

    template<typename E>
    concept ReflectableEnum = std::is_enum_v<E>;

    namespace detail {
        template<ReflectableEnum E>
        inline constexpr auto enumerators = std::define_static_array(std::meta::enumerators_of(^^E));
    }

    // the enumerator's name as written in the source ("BiDirectional")
    template<ReflectableEnum E>
    constexpr std::string_view enumIdentifier(const E value) {
        template for (constexpr auto enumerator : detail::enumerators<E>) {
            if (value == [:enumerator:]) return std::meta::identifier_of(enumerator);
        }
        return {};
    }

    // the enumerator's name in snake_case ("bi_directional"); empty for values that
    // are no enumerator
    template<ReflectableEnum E>
    std::string enumName(const E value) {
        return toSnakeCase(enumIdentifier(value));
    }

    // the enumerator called `name`, in snake_case or as written in the source
    template<ReflectableEnum E>
    std::optional<E> enumFromName(const std::string_view name) {
        template for (constexpr auto enumerator : detail::enumerators<E>) {
            constexpr std::string_view identifier = std::meta::identifier_of(enumerator);
            if (name == identifier || name == toSnakeCase(identifier)) return [:enumerator:];
        }
        return std::nullopt;
    }

    // every enumerator's snake_case name, comma separated, for error messages
    template<ReflectableEnum E>
    std::string enumNameList() {
        std::string list;
        template for (constexpr auto enumerator : detail::enumerators<E>) {
            if (!list.empty()) list += ", ";
            list += toSnakeCase(std::meta::identifier_of(enumerator));
        }
        return list;
    }

    // the type's name as written in the source, e.g. "PlayerDied" for Event::PlayerDied
    template<typename T>
    consteval std::string_view typeIdentifier() {
        return std::meta::identifier_of(^^T);
    }
}

#endif //METEORSHIP_REFLECTION_H
