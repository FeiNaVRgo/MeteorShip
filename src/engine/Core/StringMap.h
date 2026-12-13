#ifndef METEORSHIP_STRINGMAP_H
#define METEORSHIP_STRINGMAP_H

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace ms::engine::utility {
    struct StringHash {
        using is_transparent = void;
        std::size_t operator()(const std::string_view text) const noexcept { return std::hash<std::string_view>{}(text); }
    };

    // a map by name that can be searched with a string_view or a literal, without
    // making a std::string first
    template<typename T>
    using StringMap = std::unordered_map<std::string, T, StringHash, std::equal_to<>>;
}

#endif //METEORSHIP_STRINGMAP_H
