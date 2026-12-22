// lua_ecs_bind: see lua_game_bindings.h
#include "game/Lua/lua_game_bindings.h"
#include "engine/Scripting/LuaComponents.h"

#include <optional>
#include <stdexcept>

#include <sol/sol.hpp>

#include "game/Combat/Burning.h"
#include "game/Combat/Damage.h"
#include "engine/Physics/Rigidbody.h"
#include "engine/ECS/World.h"
#include "engine/Events/Event.h"
#include "game/Game.h"
#include "game/Lua/Hooks.h"
#include "game/Combat/DealDamage.h"
#include "game/Combat/Slowed.h"

namespace ms::lua {
    void lua_ecs_bind(sol::state& lua, Game& game) {
        auto ecsType = lua.new_usertype<engine::ecs::ECS>("ECS", sol::no_constructor,
            "create_entity", &engine::ecs::ECS::createEntity,
            // removal is queued and happens at the same safe point as everything else
            "destroy_entity", [&game](engine::ecs::ECS& ecs, engine::ecs::Entity entity) {
                if (!ecs.isEntityAlive(entity)) return;
                if (const auto world = game.getCurrentWorld(); world && &world->getECS() == &ecs) {
                    world->getEventDispatcher().push(engine::Event(engine::Event::RemoveEntity{entity}));
                } else {
                    ecs.destroyEntity(entity);
                }
            },
            "is_entity_alive", &engine::ecs::ECS::isEntityAlive,
            "alive_count", &engine::ecs::ECS::getAliveCount,
            // AI movement: blend toward this velocity at the rigidbody's max_acceleration
            "steer", [](engine::ecs::ECS& ecs, engine::ecs::Entity entity, const sf::Vector2f& velocity) {
                if (!ecs.hasComponent<engine::physics::Rigidbody>(entity)) throw std::runtime_error("steer: entity has no rigidbody");
                ecs.getComponent<engine::physics::Rigidbody>(entity).steer(velocity);
            },
            // ecs:state(entity) -> a table kept for this entity until it is removed, for a
            // script's own per-entity values (a heading, a cooldown, a counter...)
            "state", [&game](engine::ecs::ECS& ecs, engine::ecs::Entity entity) {
                if (!ecs.isEntityAlive(entity)) throw std::runtime_error("state: the entity is gone");
                return game.getScripts().entityState(entity);
            },
            // ecs:set_on_damage(entity, function(context) ... end): runs before any damage lands
            // on it and may return the damage to take instead; nil removes it
            "set_on_damage", [](engine::ecs::ECS& ecs, engine::ecs::Entity entity, sol::optional<sol::protected_function> callback) {
                if (!ecs.isEntityAlive(entity)) throw std::runtime_error("set_on_damage: the entity is gone");
                if (!callback) {
                    ecs.removeComponent<combat::OnDamage>(entity);
                    return;
                }
                auto hook = damageHook(*callback, "on_damage (set_on_damage)");
                if (auto* existing = ecs.tryGetComponent<combat::OnDamage>(entity)) existing->hook = std::move(hook);
                else ecs.addComponent<combat::OnDamage>(entity, combat::OnDamage{std::move(hook)});
            },
            "stop_steering", [](engine::ecs::ECS& ecs, engine::ecs::Entity entity) {
                if (ecs.hasComponent<engine::physics::Rigidbody>(entity)) ecs.getComponent<engine::physics::Rigidbody>(entity).stopSteering();
            },
            // ecs:damage(target, amount [, source [, damage_type]]) -> true when it landed.
            // The same path as a projectile hit (combat::dealDamage): the source (a
            // projectile counts as whoever fired it) is credited with the kill, and the
            // target flashes, plays its hit sound and triggers "hit". Prefer it to
            // health:apply_damage, which only changes the number.
            "damage", [&game](engine::ecs::ECS& ecs, engine::ecs::Entity target, float amount, sol::optional<engine::ecs::Entity> source,
                              sol::optional<combat::DamageType> type) {
                const auto world = game.getCurrentWorld();
                if (!world || &world->getECS() != &ecs) {
                    throw std::runtime_error("damage: only the running world's ecs can deal damage");
                }
                return combat::dealDamage(*world, target, {.amount = amount,
                                                            .source = source.value_or(engine::ecs::NullEntity),
                                                            .type = type.value_or(combat::DamageType::Projectile)});
            },
            // ecs:burn(target, damage_per_second, seconds [, source]) -> true when it is on fire now
            // (Combat/Burning.h); ecs:has_burning(target) says whether something is
            "burn", [](engine::ecs::ECS& ecs, const engine::ecs::Entity target, const float perSecond, const float seconds,
                       const sol::optional<engine::ecs::Entity> source) {
                return combat::setOnFire(ecs, target, perSecond, seconds, source.value_or(engine::ecs::NullEntity));
            },
            // ecs:slow(target, amount, seconds) -> true when it is slowed now, by that share or more
            // (Combat/Slowed.h; 1 freezes it); ecs:has_slowed(target), get_slowed(target).amount
            "slow", &combat::slowDown);
        // There is no ecs:update or ecs:render: a hook calling them would run every system
        // again from inside one (ECS audit, ECS7).
        // every marked component (engine/ECS/ComponentMark.h): its type, ecs:get_<name> and
        // the rest, and the `components` table
        engine::scripting::lua_components_bind(lua, ecsType);
    }
}
