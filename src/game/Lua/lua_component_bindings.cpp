// lua_component_bind: see lua_game_bindings.h
#include "game/Lua/lua_game_bindings.h"
#include "engine/Scripting/sol_optional_compat.h"

#include <optional>
#include <string>

#include <sol/sol.hpp>

#include "engine/Behavior/BehaviorTree.h"
#include "game/Combat/Damage.h"
#include "game/Enemies/Enemy.h"
#include "engine/Physics/Hitbox.h"
#include "game/Inventory/Pickup.h"
#include "game/Ship/Player.h"
#include "engine/ECS/Transform.h"
#include "engine/ECS/World.h"
#include "engine/Graphics/AnimatedSprite.h"
#include "game/Ship/PlayerSystem.h"
#include "engine/Core/Math.h"

namespace ms::lua {
    void lua_component_bind(sol::state& lua) {
        lua.new_usertype<BT::Tree>("BehaviorTreeHandle", sol::no_constructor,
            "tick_once", [](BT::Tree& tree) { (void)tree.tickOnce(); },
            "halt", &BT::Tree::haltTree);
        lua.new_usertype<BT::Blackboard>("Blackboard", sol::no_constructor,
            "get_bool", [](BT::Blackboard& blackboard, const std::string& key) {
                return blackboard.get<bool>(key);
            },
            "set_bool", [](BT::Blackboard& blackboard, const std::string& key, bool value) {
                blackboard.set(key, value);
            },
            "get_number", [](BT::Blackboard& blackboard, const std::string& key) {
                return blackboard.get<float>(key);
            },
            "set_number", [](BT::Blackboard& blackboard, const std::string& key, float value) {
                blackboard.set(key, value);
            },
            "get_string", [](BT::Blackboard& blackboard, const std::string& key) {
                return blackboard.get<std::string>(key);
            },
            "set_string", [](BT::Blackboard& blackboard, const std::string& key, const std::string& value) {
                blackboard.set(key, value);
            });
        lua.new_usertype<engine::physics::OBB2D>("OBB2D",
            sol::constructors<sol::types<const sf::FloatRect&>,
                              sol::types<sf::Vector2f, sf::Vector2f, sf::Angle>>(),
            "center", &engine::physics::OBB2D::center,
            "extents", &engine::physics::OBB2D::extents,
            "update_axes", &engine::physics::OBB2D::updateAxes);
        // what an enemy's on_spawn / on_death / on_contact gets
        lua.new_usertype<enemies::EnemyContext>("EnemyContext", sol::no_constructor,
            "world", sol::property([](enemies::EnemyContext& context) -> engine::World& { return context.world; }),
            "entity", sol::readonly_property([](const enemies::EnemyContext& context) { return context.entity; }),
            // on_death: who killed it (nil when unknown)
            "killer", sol::readonly_property([](const enemies::EnemyContext& context) {
                return context.killer == engine::ecs::NullEntity ? std::nullopt : std::optional(context.killer);
            }),
            // on_contact: the ship it touched
            "ship", sol::readonly_property([](const enemies::EnemyContext& context) {
                return context.ship == engine::ecs::NullEntity ? std::nullopt : std::optional(context.ship);
            }));
        // what a world:spawn_pickup on_collect gets
        lua.new_usertype<inventory::PickupContext>("PickupContext", sol::no_constructor,
            "world", sol::property([](inventory::PickupContext& context) -> engine::World& { return context.world; }),
            "pickup", sol::readonly_property([](const inventory::PickupContext& context) { return context.pickup; }),
            "ship", sol::readonly_property([](const inventory::PickupContext& context) { return context.ship; }),
            "position", sol::readonly_property([](const inventory::PickupContext& context) { return context.position; }));
        // what an "on_damage" hook gets (enemies, the ship, ecs:set_on_damage)
        lua.new_usertype<combat::DamageContext>("DamageContext", sol::no_constructor,
            "world", sol::property([](combat::DamageContext& context) -> engine::World& { return context.world; }),
            "entity", sol::readonly_property([](const combat::DamageContext& context) { return context.entity; }),
            // what is about to land (return a number to take that much instead)
            "amount", sol::readonly_property([](const combat::DamageContext& context) { return context.amount; }),
            "damage_type", sol::readonly_property([](const combat::DamageContext& context) { return context.damageType; }),
            "critical", sol::readonly_property([](const combat::DamageContext& context) { return context.critical; }),
            "source", sol::readonly_property([](const combat::DamageContext& context) {
                return context.source == engine::ecs::NullEntity ? std::nullopt : std::optional(context.source);
            }),
            // its health before this hit (return less than this to survive it)
            "health", sol::readonly_property([](const combat::DamageContext& context) { return context.health; }));
        // what a ship "controller" function gets every step
        lua.new_usertype<ship::ShipContext>("ShipContext", sol::no_constructor,
            "world", sol::property([](ship::ShipContext& context) -> engine::World& { return context.world; }),
            "entity", sol::readonly_property([](const ship::ShipContext& context) { return context.entity; }),
            "delta_time", sol::readonly_property([](const ship::ShipContext& context) { return context.deltaTime; }),
            // the built-in W/A/S/D handling, for controllers that add to it rather than replace it
            "fly_default", [](const ship::ShipContext& context) {
                ship::flyWithKeyboard(context.world.getECS(), context.entity, context.deltaTime);
            },
            // the way the ship's nose points, length 1
            "forward", [](const ship::ShipContext& context) {
                const auto* transform = context.world.getECS().tryGetComponent<engine::ecs::Transform>(context.entity);
                return transform ? engine::core::angleToVector(transform->getRotation()) : sf::Vector2f{};
            });
        lua.new_usertype<engine::graphics::AnimatedSprite>("AnimatedSprite", sol::no_constructor,
            "sprite", &engine::graphics::AnimatedSprite::sprite,
            "rect", &engine::graphics::AnimatedSprite::rect,
            "number_of_sprites", &engine::graphics::AnimatedSprite::number_of_sprites,
            "frame_duration", &engine::graphics::AnimatedSprite::frameDuration,
            "loop", &engine::graphics::AnimatedSprite::loop,
            "finished", sol::readonly_property([](const engine::graphics::AnimatedSprite& value) { return value.finished; }),
            "update", &engine::graphics::AnimatedSprite::update,
            "create_instance", &engine::graphics::AnimatedSprite::createInstance);
    }
}
