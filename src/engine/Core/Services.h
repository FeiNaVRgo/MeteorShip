#ifndef METEORSHIP_SERVICES_H
#define METEORSHIP_SERVICES_H

// Objects a world's systems and scripts use without owning them (the assets, the audio,
// the Lua state, a game's own tables), found by their type. Whoever makes the world
// provides them, so the engine hands on a game's classes without ever naming them:
//
//   world.getServices().provide(assets);               // an AssetManager the game owns
//   auto& assets = world.service<assets::AssetManager>(); // throws when none was provided
//   if (auto* makers = world.getServices().find<spatial::EntityMakers>()) ...
//
// A service is kept by its address and never owned: it must outlive whatever looks it up.
// Systems still don't go into it: they are reached only through the ECS (ecs::System).

#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeinfo>
#include <vector>

// Clang (and so CLion's clangd) can't parse reflection yet; the game is built by GCC
#if defined(__cpp_impl_reflection)
#include <meta>
#endif

namespace ms::engine::core {
    class Services {
        // one small index per service type, handed out the first time the type is named
        static std::size_t nextId() {
            static std::size_t next = 0;
            return next++;
        }

        template<typename T>
        static std::size_t idOf() {
            static const std::size_t id = nextId();
            return id;
        }

        // the type's name for error messages ("ms::engine::assets::AssetManager")
        template<typename T>
        static std::string_view nameOf() {
#if defined(__cpp_impl_reflection)
            static constexpr std::string_view name = std::meta::display_string_of(^^T);
            return name;
#else
            return typeid(T).name();
#endif
        }

        std::vector<void*> entries; // by idOf, nullptr where nothing was provided

    public:
        // Makes `service` the one found as T, in place of any T provided before.
        template<typename T>
        void provide(T& service) {
            static_assert(!std::is_const_v<T>, "provide a service as a non-const reference");
            const auto id = idOf<T>();
            if (entries.size() <= id) entries.resize(id + 1, nullptr);
            entries[id] = &service;
        }

        // forgets the T, if one was provided
        template<typename T>
        void withdraw() {
            if (const auto id = idOf<T>(); id < entries.size()) entries[id] = nullptr;
        }

        // the T provided, or nullptr
        template<typename T>
        [[nodiscard]] T* find() const {
            const auto id = idOf<T>();
            return id < entries.size() ? static_cast<T*>(entries[id]) : nullptr;
        }

        // the T provided; throws std::logic_error naming T when there is none
        template<typename T>
        [[nodiscard]] T& get() const {
            if (auto* service = find<T>()) return *service;
            throw std::logic_error("no " + std::string(nameOf<T>()) + " was provided to this world's services");
        }

        void clear() { entries.clear(); }
    };
}

#endif //METEORSHIP_SERVICES_H
