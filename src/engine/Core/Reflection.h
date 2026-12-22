#ifndef METEORSHIP_REFLECTION_H
#define METEORSHIP_REFLECTION_H

// Small helpers on top of C++26 static reflection (<meta>, -freflection) that more than
// one part of the game needs: names in snake_case, and enums to and from those names.
// JSON files, Lua and the save state all spell enumerators the same way:
//   FormationType::BiDirectional  <->  "bi_directional"
//
// Clang (and so CLion's clangd) can't parse reflection yet. It sees stand-ins with
// the same signatures (see the #elif below), so the files that include this header
// still get working code insight. The game itself is always built by GCC.

#if defined(__cpp_impl_reflection)
#include <meta>
#endif

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>

namespace ms::engine::core {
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

#if defined(__cpp_impl_reflection)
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

    // enumName without making a string: its text lives as long as the program
    template<ReflectableEnum E>
    constexpr std::string_view enumNameView(const E value) {
        template for (constexpr auto enumerator : detail::enumerators<E>) {
            if (value == [:enumerator:]) return std::define_static_string(toSnakeCase(std::meta::identifier_of(enumerator)));
        }
        return {};
    }

    // every enumerator, in the order they are written
    template<ReflectableEnum E>
    inline constexpr auto enumValues = [] {
        std::array<E, detail::enumerators<E>.size()> values{};
        std::size_t next = 0;
        template for (constexpr auto enumerator : detail::enumerators<E>) values[next++] = [:enumerator:];
        return values;
    }();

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

    // the type's name as written in the source, e.g. "PlayerDied" for combat::PlayerDied
    template<typename T>
    consteval std::string_view typeIdentifier() {
        return std::meta::identifier_of(^^T);
    }

#elif defined(__clang__)
    // stand-ins for clangd only, never compiled into the game

    template<ReflectableEnum E>
    constexpr std::string_view enumIdentifier(E) { return {}; }

    template<ReflectableEnum E>
    std::string enumName(E) { return {}; }

    template<ReflectableEnum E>
    constexpr std::string_view enumNameView(E) { return {}; }

    template<ReflectableEnum E>
    inline constexpr std::array<E, 1> enumValues{};

    template<ReflectableEnum E>
    std::optional<E> enumFromName(std::string_view) { return std::nullopt; }

    template<ReflectableEnum E>
    std::string enumNameList() { return {}; }

    template<typename T>
    consteval std::string_view typeIdentifier() { return {}; }

#else
#error "Reflection.h needs C++26 reflection: build with GCC 16+ and -freflection"
#endif
}

#endif //METEORSHIP_REFLECTION_H
