// lua_component_bind: see lua_game_bindings.h
#include "game/Lua/lua_game_bindings.h"
#include "engine/Scripting/sol_optional_compat.h"

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include <sol/sol.hpp>

#include "engine/Behavior/BehaviorTree.h"
#include "engine/ECS/Body.h"
#include "engine/Physics/BoundingBox.h"
#include "engine/Physics/CollisionShape.h"
#include "game/Combat/Damage.h"
#include "engine/Graphics/Drawable.h"
#include "game/Enemies/Enemy.h"
#include "game/Enemies/EnemyWeapons.h"
#include "game/World/Gravity.h"
#include "game/Combat/Health.h"
#include "game/Combat/HealthBar.h"
#include "engine/Physics/Hitbox.h"
#include "engine/Physics/Immovable.h"
#include "game/Inventory/Pickup.h"
#include "game/Ship/Player.h"
#include "game/Combat/Projectile.h"
#include "engine/Physics/Rigidbody.h"
#include "engine/ECS/Scene.h"
#include "engine/ECS/Transform.h"
#include "game/Ship/TurretMountLayout.h"
#include "engine/ECS/World.h"
#include "engine/Graphics/AnimatedSprite.h"
#include "game/Inventory/Spell.h"
#include "engine/Scripting/lua_reflection.h"
#include "game/Ship/PlayerSystem.h"
#include "engine/Files/DataPath.h"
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
        lua.new_usertype<engine::behavior::BehaviorTree>("BehaviorTree", sol::constructors<sol::types<>>(),
            // a share of the tree, so Lua can keep it even after the component goes
            "tree", sol::property([](const engine::behavior::BehaviorTree& value) { return value.BTTree; }),
            "blackboard", sol::property([](engine::behavior::BehaviorTree& value) { return value.blackboard; }),
            "has_blackboard", [](const engine::behavior::BehaviorTree& value) { return static_cast<bool>(value.blackboard); });
        engine::scripting::new_reflected_usertype<engine::physics::BoundingBox>(lua, "BoundingBox", sol::constructors<sol::types<>>());
        lua.new_usertype<engine::physics::CollisionShape>("CollisionShape", sol::constructors<sol::types<>>(),
            "vertices", [](const engine::physics::CollisionShape& value) { return sol::as_table(value.getVertices()); },
            "vertex_count", [](const engine::physics::CollisionShape& value) { return value.getVertices().size(); },
            // shape:set_vertices({ sf.Vector2f, ... }): a new outline, around its entity's origin
            "set_vertices", [](engine::physics::CollisionShape& value, const sol::table& vertices) {
                std::vector<sf::Vector2f> outline;
                for (const auto& pair : vertices) outline.push_back(pair.second.as<sf::Vector2f>());
                if (outline.size() < 3) throw std::runtime_error("set_vertices: an outline needs 3 points or more");
                value = engine::physics::CollisionShape(std::move(outline));
            });
        lua["CollisionShape"]["from_vertices"] = [&lua](sol::table values) {
            std::vector<sf::Vector2f> vertices;
            for (const auto& pair : values) vertices.push_back(pair.second.as<sf::Vector2f>());
            return engine::physics::CollisionShape(std::move(vertices));
        };
        lua.new_usertype<engine::graphics::Drawable>("DrawableComponent", sol::constructors<sol::types<>>(),
            "has_vertices", [](const engine::graphics::Drawable& value) { return value.vertices.has_value(); },
            "has_texture", [](const engine::graphics::Drawable& value) { return value.texture.has_value(); },
            "has_sprite", [](const engine::graphics::Drawable& value) { return value.sprite.has_value(); },
            "glow", &engine::graphics::Drawable::glow,
            // drawn before everything that isn't, under the ships (a black hole's disk)
            "background", &engine::graphics::Drawable::background,
            // "tint" / "blink" effects in progress (seconds left, and how they look);
            // set tint_for or blink_for to start one from Lua
            "tint_for", &engine::graphics::Drawable::tintFor,
            "tint_color", &engine::graphics::Drawable::tintColor,
            "tint_glow", &engine::graphics::Drawable::tintGlow,
            "blink_for", &engine::graphics::Drawable::blinkFor,
            "blink_alpha", &engine::graphics::Drawable::blinkAlpha,
            "blink_rate", &engine::graphics::Drawable::blinkRate,
            "vertices", [](engine::graphics::Drawable& value) -> sf::VertexArray* {
                return value.vertices ? &*value.vertices : nullptr;
            },
            "set_vertices", [](engine::graphics::Drawable& value, const sf::VertexArray& vertices) { value.vertices = vertices; },
            "set_texture_from_file", [](engine::graphics::Drawable& value, const std::string& path) {
                sf::Texture texture;
                if (!texture.loadFromFile(engine::files::modDataPath(path))) {
                    throw std::runtime_error("failed to load texture: " + path);
                }
                value.texture.emplace(std::move(texture));
            },
            "set_sprite", [](engine::graphics::Drawable& value, const sf::Texture& texture, const sf::IntRect& rect, int frameCount) {
                value.sprite.emplace(texture, rect, frameCount, std::nullopt);
            },
            "sprite", [](engine::graphics::Drawable& value) -> engine::graphics::AnimatedSprite* {
                return value.sprite ? &*value.sprite : nullptr;
            });
        lua.new_usertype<enemies::Enemy>("Enemy", sol::constructors<sol::types<>>(),
            "contact_damage", &enemies::Enemy::contactDamage,
            "score_value", &enemies::Enemy::scoreValue);
        // ecs:get_enemy_weapons(e): an enemy's turrets, numbered from 1 like Lua lists.
        // fire / fire_all only ask for the shot; EnemyWeaponSystem fires it later in the
        // same step. See Enemies/EnemyWeapons.h.
        lua.new_usertype<enemies::EnemyWeapons>("EnemyWeapons", sol::no_constructor,
            "range", &enemies::EnemyWeapons::range,
            "auto_fire", &enemies::EnemyWeapons::autoFire,
            "turret_count", [](const enemies::EnemyWeapons& weapons) { return weapons.turrets.size(); },
            "is_ready", [](const enemies::EnemyWeapons& weapons, const int index) {
                return index >= 1 && weapons.ready(static_cast<std::size_t>(index - 1));
            },
            "fire", [](enemies::EnemyWeapons& weapons, const int index, const float angle) {
                return index >= 1 && weapons.requestShot(static_cast<std::size_t>(index - 1), angle);
            },
            "fire_all", [](enemies::EnemyWeapons& weapons, const float angle) { return weapons.requestAll(angle); });
        // ecs:add_health_bar(e) / get_health_bar(e): visible, always, width, height, above,
        // low_below, color, low_color, background
        engine::scripting::new_reflected_usertype_snake_case<combat::HealthBar>(lua, "HealthBar", sol::constructors<sol::types<>>());
        lua.new_usertype<engine::physics::OBB2D>("OBB2D",
            sol::constructors<sol::types<const sf::FloatRect&>,
                              sol::types<sf::Vector2f, sf::Vector2f, sf::Angle>>(),
            "center", &engine::physics::OBB2D::center,
            "extents", &engine::physics::OBB2D::extents,
            "update_axes", &engine::physics::OBB2D::updateAxes);
        lua.new_usertype<engine::physics::Hitbox>("Hitbox", sol::constructors<sol::types<>>(),
            "rectangle_count", [](const engine::physics::Hitbox& value) { return value.rectangles.size(); },
            // a copy (a reference would point into the component); set_rectangle writes one
            "get_rectangle", [](const engine::physics::Hitbox& value, std::size_t index) -> engine::physics::OBB2D {
                if (index >= value.rectangles.size()) throw std::out_of_range("hitbox rectangle index out of range");
                return value.rectangles[index];
            },
            "set_rectangle", [](engine::physics::Hitbox& value, std::size_t index, const engine::physics::OBB2D& rectangle) {
                if (index >= value.rectangles.size()) throw std::out_of_range("hitbox rectangle index out of range");
                value.rectangles[index] = rectangle;
            },
            "add_rectangle", [](engine::physics::Hitbox& value, const engine::physics::OBB2D& rectangle) {
                value.rectangles.push_back(rectangle);
            },
            "clear", [](engine::physics::Hitbox& value) { value.rectangles.clear(); });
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
        lua.new_usertype<ship::Player>("Player", sol::constructors<sol::types<>>(),
            "thrust", &ship::Player::thrust,
            "reverse_thrust", &ship::Player::reverseThrust,
            "turn_rate", &ship::Player::turnRate,
            "max_speed", &ship::Player::maxSpeed);
        lua.new_usertype<engine::graphics::AnimatedSprite>("AnimatedSprite", sol::no_constructor,
            "sprite", &engine::graphics::AnimatedSprite::sprite,
            "rect", &engine::graphics::AnimatedSprite::rect,
            "number_of_sprites", &engine::graphics::AnimatedSprite::number_of_sprites,
            "frame_duration", &engine::graphics::AnimatedSprite::frameDuration,
            "loop", &engine::graphics::AnimatedSprite::loop,
            "finished", sol::readonly_property([](const engine::graphics::AnimatedSprite& value) { return value.finished; }),
            "update", &engine::graphics::AnimatedSprite::update,
            "create_instance", &engine::graphics::AnimatedSprite::createInstance);
        lua.new_usertype<combat::Projectile>("Projectile", sol::constructors<sol::types<>>(),
            "owner", &combat::Projectile::owner,
            "life_time", &combat::Projectile::lifeTime,
            "age", &combat::Projectile::age,
            "speed_multiplier", &combat::Projectile::speedMultiplier,
            "friendly_fire", &combat::Projectile::friendlyFire,
            "piercing", &combat::Projectile::piercing,
            "penetrating", &combat::Projectile::penetrating,
            "damage_every", &combat::Projectile::damageEvery,
            "pending_removal", &combat::Projectile::pendingRemoval,
            "trigger_type", &combat::Projectile::triggerType,
            "payload_formation", &combat::Projectile::payloadFormation,
            "timer", &combat::Projectile::timer,
            "payload_count", [](const combat::Projectile& value) { return value.payload.size(); },
            "get_payload", [](const combat::Projectile& value, std::size_t index) -> inventory::ShootableSpell {
                if (index >= value.payload.size()) throw std::out_of_range("projectile payload index out of range");
                return value.payload[index];
            },
            "add_payload", [](combat::Projectile& value, const inventory::ShootableSpell& payload) {
                value.payload.push_back(payload);
            },
            "modifier_hook_count", [](const combat::Projectile& value) { return value.modifierHooks.size(); },
            "get_modifier_hook", [](const combat::Projectile& value, std::size_t index) -> inventory::ProjectileModifierHook {
                if (index >= value.modifierHooks.size()) throw std::out_of_range("projectile modifier hook index out of range");
                return value.modifierHooks[index];
            },
            "add_modifier_hook", [](combat::Projectile& value, const inventory::ProjectileModifierHook& hook) {
                value.modifierHooks.push_back(hook);
            },
            "has_hit_entity", [](const combat::Projectile& value, engine::ecs::Entity entity) { return value.hitEntities.contains(entity); },
            "mark_hit_entity", [](combat::Projectile& value, engine::ecs::Entity entity) { value.hitEntities.insert(entity); },
            "clear_hit_entities", [](combat::Projectile& value) { value.hitEntities.clear(); },
            // each target takes a projectile's damage once (a piercing one: every step it
            // is inside); clear it to let a kept (bouncing, returning) projectile hurt the
            // same target again
            "has_damaged_entity", [](const combat::Projectile& value, engine::ecs::Entity entity) {
                return value.damagedEntities.contains(entity);
            },
            "clear_damaged_entities", [](combat::Projectile& value) { value.damagedEntities.clear(); });
        auto rigidbody = engine::scripting::new_reflected_usertype<engine::physics::Rigidbody>(lua, "Rigidbody", sol::constructors<sol::types<>>());
        engine::scripting::bind_reflected_methods(rigidbody); // body:steer(velocity), body:stop_steering()
        // a pull (world::GravityWell): strength, radius, reach, falloff, and
        // well:pull_at(distance), well:orbit_speed(distance)
        auto gravityWell = engine::scripting::new_reflected_usertype_snake_case<world::GravityWell>(
            lua, "GravityWell", sol::constructors<sol::types<>>());
        engine::scripting::bind_reflected_methods(gravityWell);
        // its radius swallows (a black hole); bends the stars behind it, sizes in well radii
        lua.new_usertype<world::Horizon>("Horizon", sol::constructors<sol::types<>>());
        engine::scripting::new_reflected_usertype_snake_case<world::GravityLens>(lua, "GravityLens", sol::constructors<sol::types<>>());
        // made from a body kind (see World/Bodies.h); the seed is handed to Lua as a
        // signed integer, bit for bit, as spawn_body's `seed` takes it back
        lua.new_usertype<engine::ecs::Body>("Body", sol::constructors<sol::types<>>(),
            "kind", sol::readonly_property([](const engine::ecs::Body& body) { return body.kind; }),
            "scale", sol::readonly_property([](const engine::ecs::Body& body) { return body.scale; }),
            "seed", sol::readonly_property([](const engine::ecs::Body& body) { return static_cast<std::int64_t>(body.seed); }),
            "keep_whole", &engine::ecs::Body::keepWhole);
        // moves for nobody when things collide (a rock)
        lua.new_usertype<engine::physics::Immovable>("Immovable", sol::constructors<sol::types<>>());
        auto health = engine::scripting::new_reflected_usertype_snake_case<combat::Health>(
            lua, "Health", sol::constructors<sol::types<>>());
        engine::scripting::bind_reflected_methods(health);
        lua.new_usertype<engine::ecs::Scene>("SceneComponent", sol::constructors<sol::types<>>());
        lua.new_usertype<engine::ecs::Transform>("Transform", sol::constructors<sol::types<>>(),
            sol::base_classes, sol::bases<sf::Transformable>());
        lua.new_usertype<ship::TurretMountLayout>("TurretMountLayout", sol::constructors<sol::types<>>(),
            "mount_count", [](const ship::TurretMountLayout& value) { return value.topLeftOffsets.size(); },
            // a copy (a reference would point into the component); set_mount writes one
            "get_mount", [](const ship::TurretMountLayout& value, std::size_t index) -> sf::Vector2f {
                if (index >= value.topLeftOffsets.size()) throw std::out_of_range("turret mount index out of range");
                return value.topLeftOffsets[index];
            },
            "set_mount", [](ship::TurretMountLayout& value, std::size_t index, const sf::Vector2f& offset) {
                if (index >= value.topLeftOffsets.size()) throw std::out_of_range("turret mount index out of range");
                value.topLeftOffsets[index] = offset;
            },
            "add_mount", [](ship::TurretMountLayout& value, const sf::Vector2f& offset) {
                value.topLeftOffsets.push_back(offset);
            },
            "clear", [](ship::TurretMountLayout& value) { value.topLeftOffsets.clear(); });
    }
}
