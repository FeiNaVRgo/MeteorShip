#ifndef METEORSHIP_SYSTEM_H
#define METEORSHIP_SYSTEM_H

#include <cassert>
#include <string_view>
#include <typeinfo>

// Clang (and so CLion's clangd) can't parse reflection yet; the game is built by GCC
#if defined(__cpp_impl_reflection)
#include <meta>
#endif

namespace ms::engine {
    class World;
}

namespace ms::engine::ecs {
    template<typename Components, typename Entities>
    class BasicECS; // ECS.h; the defaults are given there

    // What a system does, so a frozen world (game over) can keep only its effects going
    enum class SystemRole {
        Simulation,  // moves the world on: input, physics, AI, health...
        Presentation // plays out how things look (animations, shader effects, lights)
    };

    // A step of the simulation. Systems run in the order they were registered.
    //
    // Systems are self-contained. Registering one hands nothing back, and the only way
    // to drive it is ECS::update. A system gets what it needs when it is constructed and
    // works through the world: it reads and writes components, raises events, and
    // reports on itself on World::getDebugStats. Anything that wants to tell a system
    // something (a key was pressed) writes it into a component the system reads.
    class System {
        World* world = nullptr;

        template<typename, typename>
        friend class BasicECS;

    public:
        virtual ~System() = default;

        [[nodiscard]] World& getWorld() const {
            assert(world != nullptr);
            return *world;
        }

        virtual void update(float) {}
        virtual void render() {}
        // drop any cached state (entity IDs, timers); called when the world is cleared
        virtual void reset() {}
        [[nodiscard]] virtual SystemRole role() const { return SystemRole::Simulation; }
    };

    // the system's class name ("BehaviorSystem", also for BehaviorSystem<MyContext>), for
    // the F1 overlay
    template<typename S>
    [[nodiscard]] std::string_view systemName() {
#if defined(__cpp_impl_reflection)
        static constexpr std::string_view name = std::meta::has_template_arguments(^^S)
                                                     ? std::meta::identifier_of(std::meta::template_of(^^S))
                                                     : std::meta::identifier_of(^^S);
        return name;
#else
        return typeid(S).name();
#endif
    }
}

#endif //METEORSHIP_SYSTEM_H
