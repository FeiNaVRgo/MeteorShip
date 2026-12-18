#ifndef METEORSHIP_MARKNAME_H
#define METEORSHIP_MARKNAME_H

// A name fixed at compile time, for marks (C++26 annotations: engine/ECS/ComponentMark.h,
// engine/Scripting/LuaMarks.h). An annotation can't hold a string literal (it isn't a
// constant a template could take), so a mark keeps the characters themselves.

#include <cstddef>
#include <string_view>

namespace ms::engine::core {
    struct MarkName {
        static constexpr std::size_t Capacity = 40;
        char text[Capacity]{};

        consteval MarkName() = default;
        template<std::size_t N>
        consteval MarkName(const char (&name)[N]) { // NOLINT(google-explicit-constructor): .lua_type = "Name"
            if (N > Capacity) throw "a name in a mark is too long for MarkName";
            for (std::size_t i = 0; i + 1 < N; ++i) text[i] = name[i];
        }

        [[nodiscard]] constexpr std::string_view view() const { return text; }
        [[nodiscard]] constexpr bool empty() const { return text[0] == '\0'; }
    };
}

#endif //METEORSHIP_MARKNAME_H
