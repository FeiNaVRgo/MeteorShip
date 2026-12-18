// lua_component_bind: see lua_game_bindings.h
#include "game/Lua/lua_game_bindings.h"
#include "engine/Scripting/sol_optional_compat.h"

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
#include "engine/Scripting/LuaBind.h"

namespace ms::lua {
    void lua_component_bind(sol::state& lua) {
        using namespace engine::scripting;
        lua.new_usertype<BT::Tree>("BehaviorTreeHandle", sol::no_constructor,
            "tick_once", [](BT::Tree& tree) { (void)tree.tickOnce(); },
            "halt", &BT::Tree::haltTree);
        // blackboard:get_bool(key) / set_bool(key, value), and the same for number and string
        auto blackboard = lua.new_usertype<BT::Blackboard>("Blackboard", sol::no_constructor);
        const auto entries = [&]<typename V>(const std::string& kind) {
            blackboard["get_" + kind] = [](BT::Blackboard& board, const std::string& key) { return board.get<V>(key); };
            blackboard["set_" + kind] = [](BT::Blackboard& board, const std::string& key, const V& value) { board.set(key, value); };
        };
        entries.operator()<bool>("bool");
        entries.operator()<float>("number");
        entries.operator()<std::string>("string");
        lua.new_usertype<engine::physics::OBB2D>("OBB2D",
            sol::constructors<sol::types<const sf::FloatRect&>,
                              sol::types<sf::Vector2f, sf::Vector2f, sf::Angle>>(),
            "center", &engine::physics::OBB2D::center,
            "extents", &engine::physics::OBB2D::extents,
            "update_axes", &engine::physics::OBB2D::updateAxes);
        // what an enemy's on_spawn / on_death (killer) / on_contact (ship) gets
        bind_view<enemies::EnemyContext>(lua, "EnemyContext");
        // what a world:spawn_pickup on_collect gets
        bind_view<inventory::PickupContext>(lua, "PickupContext");
        // what an "on_damage" hook gets (enemies, the ship, ecs:set_on_damage): return a
        // number to take that much instead; less than `health` survives the hit
        bind_view<combat::DamageContext>(lua, "DamageContext");
        // what a ship "controller" function gets every step
        bind_view<ship::ShipContext>(lua, "ShipContext")
            // the built-in W/A/S/D handling, for controllers that add to it rather than replace it
            .method("fly_default", [](const ship::ShipContext& context) {
                ship::flyWithKeyboard(context.world, context.entity, context.deltaTime);
            })
            // the way the ship's nose points, length 1
            .method("forward", [](const ship::ShipContext& context) {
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
