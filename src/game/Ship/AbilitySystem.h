#ifndef METEORSHIP_ABILITYSYSTEM_H
#define METEORSHIP_ABILITYSYSTEM_H

#include <algorithm>
#include <cstddef>
#include <vector>

#include <SFML/Graphics/RenderWindow.hpp>

#include "engine/ECS/ECS.h"
#include "engine/ECS/World.h"
#include "ui/Console.h"
#include "game/Ship/Abilities.h"
#include "game/Ship/Controls.h"
#include "game/Ship/ShipEvents.h"
#include "game/Combat/Queries.h"

namespace ms::ship {
    // The pilot's abilities (Abilities): counts their cooldowns and durations
    // down, uses one when its key goes down while it is ready (and not still running),
    // and calls its end when its duration runs out. Each use triggers the "ability" action
    // on the ship and puts the ability on cooldown, unless its use function said it wasn't
    // used. A destroyed ship uses nothing, and keys typed into the console, or while the
    // game window isn't in front, don't count.
    class AbilitySystem : public engine::ecs::System {
        struct Call {
            engine::ecs::Entity ship;
            std::size_t index;
            bool end; // the end call, not a use
        };
        std::vector<Call> calls;

    public:
        void update(const float deltaTime) override {
            auto& world = getWorld();
            auto& ecs = world.getECS();
            // SFML reads the keyboard whichever window has it, so typing elsewhere would count
            const bool typing = ui::Console::isOpen() || !world.getMainWindow().hasFocus();
            const auto& controls = controlsOf(world);
            // collected first: uses run Lua, which may add entities while the view walks
            calls.clear();
            ecs.view<Abilities>().each([&](const engine::ecs::Entity ship, Abilities& abilities) {
                const bool alive = !combat::isDead(ecs, ship);
                for (std::size_t index = 0; index < abilities.list.size(); ++index) {
                    auto& ability = abilities.list[index];
                    ability.remaining = std::max(0.f, ability.remaining - deltaTime);
                    if (ability.active > 0.f) {
                        ability.active = std::max(0.f, ability.active - deltaTime);
                        if (ability.active == 0.f && ability.end) calls.push_back({ship, index, true});
                    }
                    const auto input = abilityInput(controls, ability.key, ability.action);
                    const bool down = alive && !typing && input && engine::input::isDown(*input);
                    // not while it is still running: its end call comes first
                    if (down && !ability.keyWasDown && ability.ready() && ability.active == 0.f && ability.use) {
                        calls.push_back({ship, index, false});
                    }
                    ability.keyWasDown = down;
                }
            });

            for (const auto& [ship, index, end] : calls) {
                // looked up again for each: an earlier call may have changed the ship
                auto* abilities = ecs.tryGetComponent<Abilities>(ship);
                if (!abilities || index >= abilities->list.size()) continue;
                const auto& ability = abilities->list[index];
                AbilityContext context{.world = world, .entity = ship, .name = ability.name,
                                                   .cooldown = ability.cooldown, .duration = ability.duration};
                if (end) {
                    const auto call = ability.end; // a copy: it may change the ship's components
                    call(context);
                    continue;
                }
                const auto use = ability.use;
                if (!use(context)) continue;
                if (auto* after = ecs.tryGetComponent<Abilities>(ship); after && index < after->list.size()) {
                    auto& used = after->list[index];
                    used.remaining = std::max(0.f, context.cooldown);
                    used.active = std::max(0.f, context.duration);
                }
                world.raise(AbilityUsed{.entity = ship, .ability = engine::core::Name(context.name)});
            }
        }

        void reset() override { calls.clear(); }
    };
}

#endif //METEORSHIP_ABILITYSYSTEM_H
