#ifndef METEORSHIP_TYPELIST_H
#define METEORSHIP_TYPELIST_H

// A compile-time list of types, so one list (the game's events, the components Lua
// sees...) can drive every place that needs it instead of being written out again.

#include <cstddef>
#include <type_traits>
#include <variant>

namespace ms::engine::core {
    template<typename... Ts>
    struct TypeList {
        static constexpr std::size_t size = sizeof...(Ts);

        template<typename T>
        static constexpr bool contains = (std::is_same_v<T, Ts> || ...);

        // T's place in the list, from 0; `size` when it isn't in it
        template<typename T>
        static constexpr std::size_t indexOf = [] {
            std::size_t index = 0;
            (void)((std::is_same_v<T, Ts> || (++index, false)) || ...);
            return index;
        }();

        // calls f.template operator()<T>() for every T in order
        template<typename F>
        static constexpr void forEach(F&& f) {
            (f.template operator()<Ts>(), ...);
        }

        // Template<Ts...>, e.g. apply<std::variant>
        template<template<typename...> class Template>
        using apply = Template<Ts...>;
    };

    namespace detail {
        template<typename... Lists>
        struct Concat;
        template<>
        struct Concat<> {
            using type = TypeList<>;
        };
        template<typename... As>
        struct Concat<TypeList<As...>> {
            using type = TypeList<As...>;
        };
        template<typename... As, typename... Bs, typename... Rest>
        struct Concat<TypeList<As...>, TypeList<Bs...>, Rest...> {
            using type = typename Concat<TypeList<As..., Bs...>, Rest...>::type;
        };

        template<typename Variant>
        struct FromVariant;
        template<typename... Ts>
        struct FromVariant<std::variant<Ts...>> {
            using type = TypeList<Ts...>;
        };
    }

    template<typename... Lists>
    using ConcatTypeLists = typename detail::Concat<Lists...>::type;

    // the alternatives of a std::variant as a TypeList
    template<typename Variant>
    using VariantTypes = typename detail::FromVariant<Variant>::type;
}

#endif //METEORSHIP_TYPELIST_H
