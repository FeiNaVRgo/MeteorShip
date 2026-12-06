// lua_component_bind: see lua_game_bindings.h
#include "game/LuaBindings/lua_game_bindings.h"
#include "engine/LuaBindings/sol_optional_compat.h"

#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include <sol/sol.hpp>

#include "engine/Components/BehaviorTree.h"
#include "engine/Components/Body.h"
#include "engine/Components/BoundingBox.h"
#include "engine/Components/CollisionShape.h"
#include "game/Components/Damage.h"
#include "engine/Components/Drawable.h"
#include "game/Components/Enemy.h"
#include "game/Components/EnemyWeapons.h"
#include "game/Components/Gravity.h"
#include "game/Components/Health.h"
#include "game/Components/HealthBar.h"
#include "engine/Components/Hitbox.h"
#include "engine/Components/Immovable.h"
#include "game/Components/Pickup.h"
#include "game/Components/Player.h"
#include "game/Components/Projectile.h"
#include "engine/Components/Rigidbody.h"
#include "engine/Components/Scene.h"
#include "engine/Components/Transform.h"
#include "game/Components/TurretMountLayout.h"
#include "engine/ECS/World.h"
#include "engine/Graphics/AnimatedSprite.h"
#include "game/Inventory/Spell.h"
#include "engine/LuaBindings/lua_reflection.h"
#include "game/Systems/Player/PlayerSystem.h"
#include "engine/Utility/DataPath.h"
#include "engine/Utility/Math.h"

namespace ms::scripting {
    void lua_component_bind(sol::state& lua) {
        using namespace components;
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
        lua.new_usertype<engine::components::BehaviorTree>("BehaviorTree", sol::constructors<sol::types<>>(),
            // a share of the tree, so Lua can keep it even after the component goes
            "tree", sol::property([](const engine::components::BehaviorTree& value) { return value.BTTree; }),
            "blackboard", sol::property([](engine::components::BehaviorTree& value) { return value.blackboard; }),
            "has_blackboard", [](const engine::components::BehaviorTree& value) { return static_cast<bool>(value.blackboard); });
        engine::scripting::new_reflected_usertype<engine::components::BoundingBox>(lua, "BoundingBox", sol::constructors<sol::types<>>());
        lua.new_usertype<engine::components::CollisionShape>("CollisionShape", sol::constructors<sol::types<>>(),
            "vertices", [](const engine::components::CollisionShape& value) { return sol::as_table(value.getVertices()); },
            "vertex_count", [](const engine::components::CollisionShape& value) { return value.getVertices().size(); },
            // shape:set_vertices({ sf.Vector2f, ... }): a new outline, around its entity's origin
            "set_vertices", [](engine::components::CollisionShape& value, const sol::table& vertices) {
                std::vector<sf::Vector2f> outline;
                for (const auto& pair : vertices) outline.push_back(pair.second.as<sf::Vector2f>());
                if (outline.size() < 3) throw std::runtime_error("set_vertices: an outline needs 3 points or more");
                value = engine::components::CollisionShape(std::move(outline));
            });
        lua["CollisionShape"]["from_vertices"] = [&lua](sol::table values) {
            std::vector<sf::Vector2f> vertices;
            for (const auto& pair : values) vertices.push_back(pair.second.as<sf::Vector2f>());
            return engine::components::CollisionShape(std::move(vertices));
        };
        lua.new_usertype<engine::components::Drawable>("DrawableComponent", sol::constructors<sol::types<>>(),
            "has_vertices", [](const engine::components::Drawable& value) { return value.vertices.has_value(); },
            "has_texture", [](const engine::components::Drawable& value) { return value.texture.has_value(); },
            "has_sprite", [](const engine::components::Drawable& value) { return value.sprite.has_value(); },
            "glow", &engine::components::Drawable::glow,
            // drawn before everything that isn't, under the ships (a black hole's disk)
            "background", &engine::components::Drawable::background,
            // "tint" / "blink" effects in progress (seconds left, and how they look);
            // set tint_for or blink_for to start one from Lua
            "tint_for", &engine::components::Drawable::tintFor,
            "tint_color", &engine::components::Drawable::tintColor,
            "tint_glow", &engine::components::Drawable::tintGlow,
            "blink_for", &engine::components::Drawable::blinkFor,
            "blink_alpha", &engine::components::Drawable::blinkAlpha,
            "blink_rate", &engine::components::Drawable::blinkRate,
            "vertices", [](engine::components::Drawable& value) -> sf::VertexArray* {
                return value.vertices ? &*value.vertices : nullptr;
            },
            "set_vertices", [](engine::components::Drawable& value, const sf::VertexArray& vertices) { value.vertices = vertices; },
            "set_texture_from_file", [](engine::components::Drawable& value, const std::string& path) {
                sf::Texture texture;
                if (!texture.loadFromFile(engine::utility::modDataPath(path))) {
                    throw std::runtime_error("failed to load texture: " + path);
                }
                value.texture.emplace(std::move(texture));
            },
            "set_sprite", [](engine::components::Drawable& value, const sf::Texture& texture, const sf::IntRect& rect, int frameCount) {
                value.sprite.emplace(texture, rect, frameCount, std::nullopt);
            },
            "sprite", [](engine::components::Drawable& value) -> engine::graphics::AnimatedSprite* {
                return value.sprite ? &*value.sprite : nullptr;
            });
        lua.new_usertype<Enemy>("Enemy", sol::constructors<sol::types<>>(),
            "contact_damage", &Enemy::contactDamage,
            "score_value", &Enemy::scoreValue);
        // ecs:get_enemy_weapons(e): an enemy's turrets, numbered from 1 like Lua lists.
        // fire / fire_all only ask for the shot; EnemyWeaponSystem fires it later in the
        // same step. See Components/EnemyWeapons.h.
        lua.new_usertype<EnemyWeapons>("EnemyWeapons", sol::no_constructor,
            "range", &EnemyWeapons::range,
            "auto_fire", &EnemyWeapons::autoFire,
            "turret_count", [](const EnemyWeapons& weapons) { return weapons.turrets.size(); },
            "is_ready", [](const EnemyWeapons& weapons, const int index) {
                return index >= 1 && weapons.ready(static_cast<std::size_t>(index - 1));
            },
            "fire", [](EnemyWeapons& weapons, const int index, const float angle) {
                return index >= 1 && weapons.requestShot(static_cast<std::size_t>(index - 1), angle);
            },
            "fire_all", [](EnemyWeapons& weapons, const float angle) { return weapons.requestAll(angle); });
        // ecs:add_health_bar(e) / get_health_bar(e): visible, always, width, height, above,
        // low_below, color, low_color, background
        engine::scripting::new_reflected_usertype_snake_case<HealthBar>(lua, "HealthBar", sol::constructors<sol::types<>>());
        lua.new_usertype<engine::components::OBB2D>("OBB2D",
            sol::constructors<sol::types<const sf::FloatRect&>,
                              sol::types<sf::Vector2f, sf::Vector2f, sf::Angle>>(),
            "center", &engine::components::OBB2D::center,
            "extents", &engine::components::OBB2D::extents,
            "update_axes", &engine::components::OBB2D::updateAxes);
        lua.new_usertype<engine::components::Hitbox>("Hitbox", sol::constructors<sol::types<>>(),
            "rectangle_count", [](const engine::components::Hitbox& value) { return value.rectangles.size(); },
            // a copy (a reference would point into the component); set_rectangle writes one
            "get_rectangle", [](const engine::components::Hitbox& value, std::size_t index) -> engine::components::OBB2D {
                if (index >= value.rectangles.size()) throw std::out_of_range("hitbox rectangle index out of range");
                return value.rectangles[index];
            },
            "set_rectangle", [](engine::components::Hitbox& value, std::size_t index, const engine::components::OBB2D& rectangle) {
                if (index >= value.rectangles.size()) throw std::out_of_range("hitbox rectangle index out of range");
                value.rectangles[index] = rectangle;
            },
            "add_rectangle", [](engine::components::Hitbox& value, const engine::components::OBB2D& rectangle) {
                value.rectangles.push_back(rectangle);
            },
            "clear", [](engine::components::Hitbox& value) { value.rectangles.clear(); });
        // what an enemy's on_spawn / on_death / on_contact gets
        lua.new_usertype<EnemyContext>("EnemyContext", sol::no_constructor,
            "world", sol::property([](EnemyContext& context) -> engine::World& { return context.world; }),
            "entity", sol::readonly_property([](const EnemyContext& context) { return context.entity; }),
            // on_death: who killed it (nil when unknown)
            "killer", sol::readonly_property([](const EnemyContext& context) {
                return context.killer == engine::ecs::NullEntity ? std::nullopt : std::optional(context.killer);
            }),
            // on_contact: the ship it touched
            "ship", sol::readonly_property([](const EnemyContext& context) {
                return context.ship == engine::ecs::NullEntity ? std::nullopt : std::optional(context.ship);
            }));
        // what a world:spawn_pickup on_collect gets
        lua.new_usertype<PickupContext>("PickupContext", sol::no_constructor,
            "world", sol::property([](PickupContext& context) -> engine::World& { return context.world; }),
            "pickup", sol::readonly_property([](const PickupContext& context) { return context.pickup; }),
            "ship", sol::readonly_property([](const PickupContext& context) { return context.ship; }),
            "position", sol::readonly_property([](const PickupContext& context) { return context.position; }));
        // what an "on_damage" hook gets (enemies, the ship, ecs:set_on_damage)
        lua.new_usertype<DamageContext>("DamageContext", sol::no_constructor,
            "world", sol::property([](DamageContext& context) -> engine::World& { return context.world; }),
            "entity", sol::readonly_property([](const DamageContext& context) { return context.entity; }),
            // what is about to land (return a number to take that much instead)
            "amount", sol::readonly_property([](const DamageContext& context) { return context.amount; }),
            "damage_type", sol::readonly_property([](const DamageContext& context) { return context.damageType; }),
            "critical", sol::readonly_property([](const DamageContext& context) { return context.critical; }),
            "source", sol::readonly_property([](const DamageContext& context) {
                return context.source == engine::ecs::NullEntity ? std::nullopt : std::optional(context.source);
            }),
            // its health before this hit (return less than this to survive it)
            "health", sol::readonly_property([](const DamageContext& context) { return context.health; }));
        // what a ship "controller" function gets every step
        lua.new_usertype<ShipContext>("ShipContext", sol::no_constructor,
            "world", sol::property([](ShipContext& context) -> engine::World& { return context.world; }),
            "entity", sol::readonly_property([](const ShipContext& context) { return context.entity; }),
            "delta_time", sol::readonly_property([](const ShipContext& context) { return context.deltaTime; }),
            // the built-in W/A/S/D handling, for controllers that add to it rather than replace it
            "fly_default", [](const ShipContext& context) {
                systems::flyWithKeyboard(context.world.getECS(), context.entity, context.deltaTime);
            },
            // the way the ship's nose points, length 1
            "forward", [](const ShipContext& context) {
                const auto* transform = context.world.getECS().tryGetComponent<engine::components::Transform>(context.entity);
                return transform ? engine::utility::angleToVector(transform->getRotation()) : sf::Vector2f{};
            });
        lua.new_usertype<Player>("Player", sol::constructors<sol::types<>>(),
            "thrust", &Player::thrust,
            "reverse_thrust", &Player::reverseThrust,
            "turn_rate", &Player::turnRate,
            "max_speed", &Player::maxSpeed);
        lua.new_usertype<engine::graphics::AnimatedSprite>("AnimatedSprite", sol::no_constructor,
            "sprite", &engine::graphics::AnimatedSprite::sprite,
            "rect", &engine::graphics::AnimatedSprite::rect,
            "number_of_sprites", &engine::graphics::AnimatedSprite::number_of_sprites,
            "frame_duration", &engine::graphics::AnimatedSprite::frameDuration,
            "loop", &engine::graphics::AnimatedSprite::loop,
            "finished", sol::readonly_property([](const engine::graphics::AnimatedSprite& value) { return value.finished; }),
            "update", &engine::graphics::AnimatedSprite::update,
            "create_instance", &engine::graphics::AnimatedSprite::createInstance);
        lua.new_usertype<Projectile>("Projectile", sol::constructors<sol::types<>>(),
            "owner", &Projectile::owner,
            "life_time", &Projectile::lifeTime,
            "age", &Projectile::age,
            "speed_multiplier", &Projectile::speedMultiplier,
            "friendly_fire", &Projectile::friendlyFire,
            "piercing", &Projectile::piercing,
            "penetrating", &Projectile::penetrating,
            "damage_every", &Projectile::damageEvery,
            "pending_removal", &Projectile::pendingRemoval,
            "trigger_type", &Projectile::triggerType,
            "payload_formation", &Projectile::payloadFormation,
            "timer", &Projectile::timer,
            "payload_count", [](const Projectile& value) { return value.payload.size(); },
            "get_payload", [](const Projectile& value, std::size_t index) -> inventory::ShootableSpell {
                if (index >= value.payload.size()) throw std::out_of_range("projectile payload index out of range");
                return value.payload[index];
            },
            "add_payload", [](Projectile& value, const inventory::ShootableSpell& payload) {
                value.payload.push_back(payload);
            },
            "modifier_hook_count", [](const Projectile& value) { return value.modifierHooks.size(); },
            "get_modifier_hook", [](const Projectile& value, std::size_t index) -> inventory::ProjectileModifierHook {
                if (index >= value.modifierHooks.size()) throw std::out_of_range("projectile modifier hook index out of range");
                return value.modifierHooks[index];
            },
            "add_modifier_hook", [](Projectile& value, const inventory::ProjectileModifierHook& hook) {
                value.modifierHooks.push_back(hook);
            },
            "has_hit_entity", [](const Projectile& value, engine::ecs::Entity entity) { return value.hitEntities.contains(entity); },
            "mark_hit_entity", [](Projectile& value, engine::ecs::Entity entity) { value.hitEntities.insert(entity); },
            "clear_hit_entities", [](Projectile& value) { value.hitEntities.clear(); },
            // each target takes a projectile's damage once (a piercing one: every step it
            // is inside); clear it to let a kept (bouncing, returning) projectile hurt the
            // same target again
            "has_damaged_entity", [](const Projectile& value, engine::ecs::Entity entity) {
                return value.damagedEntities.contains(entity);
            },
            "clear_damaged_entities", [](Projectile& value) { value.damagedEntities.clear(); });
        auto rigidbody = engine::scripting::new_reflected_usertype<engine::components::Rigidbody>(lua, "Rigidbody", sol::constructors<sol::types<>>());
        engine::scripting::bind_reflected_methods(rigidbody); // body:steer(velocity), body:stop_steering()
        // a pull (components::GravityWell): strength, radius, reach, falloff, and
        // well:pull_at(distance), well:orbit_speed(distance)
        auto gravityWell = engine::scripting::new_reflected_usertype_snake_case<GravityWell>(
            lua, "GravityWell", sol::constructors<sol::types<>>());
        engine::scripting::bind_reflected_methods(gravityWell);
        // its radius swallows (a black hole); bends the stars behind it, sizes in well radii
        lua.new_usertype<Horizon>("Horizon", sol::constructors<sol::types<>>());
        engine::scripting::new_reflected_usertype_snake_case<GravityLens>(lua, "GravityLens", sol::constructors<sol::types<>>());
        // made from a body kind (see Scripting/Bodies.h); the seed is handed to Lua as a
        // signed integer, bit for bit, as spawn_body's `seed` takes it back
        lua.new_usertype<engine::components::Body>("Body", sol::constructors<sol::types<>>(),
            "kind", sol::readonly_property([](const engine::components::Body& body) { return body.kind; }),
            "scale", sol::readonly_property([](const engine::components::Body& body) { return body.scale; }),
            "seed", sol::readonly_property([](const engine::components::Body& body) { return static_cast<std::int64_t>(body.seed); }),
            "keep_whole", &engine::components::Body::keepWhole);
        // moves for nobody when things collide (a rock)
        lua.new_usertype<engine::components::Immovable>("Immovable", sol::constructors<sol::types<>>());
        auto health = engine::scripting::new_reflected_usertype_snake_case<Health>(
            lua, "Health", sol::constructors<sol::types<>>());
        engine::scripting::bind_reflected_methods(health);
        lua.new_usertype<engine::components::Scene>("SceneComponent", sol::constructors<sol::types<>>());
        lua.new_usertype<engine::components::Transform>("Transform", sol::constructors<sol::types<>>(),
            sol::base_classes, sol::bases<sf::Transformable>());
        lua.new_usertype<TurretMountLayout>("TurretMountLayout", sol::constructors<sol::types<>>(),
            "mount_count", [](const TurretMountLayout& value) { return value.topLeftOffsets.size(); },
            // a copy (a reference would point into the component); set_mount writes one
            "get_mount", [](const TurretMountLayout& value, std::size_t index) -> sf::Vector2f {
                if (index >= value.topLeftOffsets.size()) throw std::out_of_range("turret mount index out of range");
                return value.topLeftOffsets[index];
            },
            "set_mount", [](TurretMountLayout& value, std::size_t index, const sf::Vector2f& offset) {
                if (index >= value.topLeftOffsets.size()) throw std::out_of_range("turret mount index out of range");
                value.topLeftOffsets[index] = offset;
            },
            "add_mount", [](TurretMountLayout& value, const sf::Vector2f& offset) {
                value.topLeftOffsets.push_back(offset);
            },
            "clear", [](TurretMountLayout& value) { value.topLeftOffsets.clear(); });
    }
}
