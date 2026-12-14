// lua_ecs_bind: see lua_game_bindings.h
#include "game/Lua/lua_game_bindings.h"
#include "game/Lua/lua_component_access.h"
#include "game/Pilots/lua_pilot_bindings.h"

#include <algorithm>
#include <optional>
#include <stdexcept>

#include <sol/sol.hpp>

#include "game/Combat/Damage.h"
#include "engine/Physics/Rigidbody.h"
#include "engine/ECS/World.h"
#include "engine/Events/Event.h"
#include "game/Game.h"
#include "game/Lua/HookAnswer.h"
#include "engine/Scripting/LuaCall.h"
#include "game/Combat/DealDamage.h"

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
                auto hook = [callback = *callback](combat::DamageContext& context) {
                    const auto result = callback(context);
                    if (!engine::scripting::checkLuaResult(result, "on_damage (set_on_damage)")) return;
                    if (const auto amount = numberAnswer(result, "on_damage (set_on_damage)")) {
                        context.amount = std::max(0.f, *amount);
                    }
                };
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
            });
        // There is no ecs:update or ecs:render: a hook calling them would run every system
        // again from inside one (ECS audit, ECS7).
        lua_body_access_bind(lua, ecsType);
        lua_drawable_access_bind(lua, ecsType);
        lua_actor_access_bind(lua, ecsType);
        lua_stats_access_bind(lua, ecsType);
        pilots::lua_pilot_access_bind(lua, ecsType);   // pilot_stats, abilities
    }
}
