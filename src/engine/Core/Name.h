#ifndef METEORSHIP_NAME_H
#define METEORSHIP_NAME_H

// A short string kept for the whole run and handed around as a number. An event must be
// trivially copyable (engine/Events/Event.h), so one that carries a word (a script's
// action, an ability's name) carries a Name; Lua reads and writes it as a string.
//
//   const core::Name action("dash");
//   action.view() == "dash"; core::Name("dash") == action;

#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <unordered_map>

#include "engine/Core/StringMap.h"

namespace ms::engine::core {
    class Name {
        std::uint32_t index = 0; // 0: the empty name

        struct Table {
            std::deque<std::string> texts{std::string()}; // a deque: its strings never move
            std::unordered_map<std::string_view, std::uint32_t, StringHash, std::equal_to<>> indices{{"", 0}};
        };

        static Table& table() {
            static Table names;
            return names;
        }

    public:
        constexpr Name() = default;

        explicit Name(const std::string_view text) {
            auto& names = table();
            if (const auto found = names.indices.find(text); found != names.indices.end()) {
                index = found->second;
                return;
            }
            index = static_cast<std::uint32_t>(names.texts.size());
            const auto& kept = names.texts.emplace_back(text);
            names.indices.emplace(kept, index);
        }

        [[nodiscard]] std::string_view view() const { return table().texts[index]; }
        [[nodiscard]] bool empty() const { return index == 0; }

        friend bool operator==(Name, Name) = default;
    };
}

#endif //METEORSHIP_NAME_H
