#ifndef METEORSHIP_ENTITY_H
#define METEORSHIP_ENTITY_H

// Entity handles and component type ids, shared by every part of the ECS.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <typeinfo>
#include <utility>

// Clang (and so CLion's clangd) can't parse reflection yet; the game is built by GCC
#if defined(__cpp_impl_reflection)
#include <meta>
#endif

namespace ms::engine::ecs {
    // An Entity is a handle: the low 20 bits are the slot index, the high 12 bits
    // the slot's version. Destroying an entity bumps its slot's version, so an old
    // handle never matches the entity that later reuses the slot.
    using Entity = std::uint32_t;
    using Version = std::uint32_t;
    // a component type's index into a world's pools; there is no limit on how many
    using ComponentType = std::size_t;

    inline constexpr std::uint32_t EntityIndexBits = 20;
    inline constexpr std::uint32_t EntityVersionBits = 32 - EntityIndexBits;
    inline constexpr std::uint32_t EntityIndexMask = (1u << EntityIndexBits) - 1u;
    inline constexpr std::uint32_t EntityVersionMask = (1u << EntityVersionBits) - 1u;
    inline constexpr std::uint32_t MaxEntityIndex = EntityIndexMask; // one past the last usable slot
    inline constexpr Version MaxEntityVersion = EntityVersionMask;

    // A handle that is never alive. Use it (or std::optional) for "no entity";
    // 0 is a real entity, normally the player.
    inline constexpr Entity NullEntity = 0xFFFFFFFFu;

    [[nodiscard]] constexpr std::uint32_t indexOf(const Entity entity) { return entity & EntityIndexMask; }
    [[nodiscard]] constexpr Version versionOf(const Entity entity) { return entity >> EntityIndexBits; }
    [[nodiscard]] constexpr Entity makeEntity(const std::uint32_t index, const Version version) {
        return (version << EntityIndexBits) | (index & EntityIndexMask);
    }

    // the two entities, smaller handle first, so (a, b) and (b, a) are the same pair
    [[nodiscard]] constexpr std::pair<Entity, Entity> orderedPair(const Entity first, const Entity second) {
        return std::minmax(first, second);
    }

    // one number per unordered pair of entities, for hash sets of contacts
    [[nodiscard]] constexpr std::uint64_t pairKey(const Entity first, const Entity second) {
        const auto [low, high] = orderedPair(first, second);
        return (static_cast<std::uint64_t>(low) << 32) | high;
    }

    namespace detail {
        inline ComponentType nextComponentTypeId() {
            static ComponentType nextId = 0;
            return nextId++;
        }
    }

    // A small id per component type, handed out the first time the type is used.
    template<typename T>
    [[nodiscard]] ComponentType componentTypeId() {
        static const ComponentType id = detail::nextComponentTypeId();
        return id;
    }

    // the component type's name for error messages ("ms::engine::ecs::Transform")
    template<typename T>
    [[nodiscard]] std::string_view componentTypeName() {
#if defined(__cpp_impl_reflection)
        static constexpr std::string_view name = std::meta::display_string_of(^^T);
        return name;
#else
        return typeid(T).name();
#endif
    }
}

#endif //METEORSHIP_ENTITY_H
