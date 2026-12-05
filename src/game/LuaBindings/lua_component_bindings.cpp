// lua_component_bind: see lua_game_bindings.h
#include "LuaBindings/lua_game_bindings.h"
#include "LuaBindings/sol_optional_compat.h"

#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include <sol/sol.hpp>

#include "Components/BehaviorTree.h"
#include "Components/BoundingBox.h"
#include "Components/CollisionShape.h"
#include "Components/Damage.h"
#include "Components/Drawable.h"
#include "Components/Enemy.h"
#include "Components/EnemyWeapons.h"
#include "Components/Health.h"
#include "Components/HealthBar.h"
#include "Components/Hitbox.h"
#include "Components/Pickup.h"
#include "Components/Player.h"
#include "Components/Projectile.h"
#include "Components/Rigidbody.h"
#include "Components/Scene.h"
#include "Components/Transform.h"
#include "Components/TurretMountLayout.h"
#include "ECS/World.h"
#include "Graphics/AnimatedSprite.h"
#include "Inventory/Spell.h"
#include "LuaBindings/lua_reflection.h"
#include "Systems/Player/PlayerSystem.h"
#include "Utility/DataPath.h"
#include "Utility/Math.h"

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
        lua.new_usertype<BehaviorTree>("BehaviorTree", sol::constructors<sol::types<>>(),
            // a share of the tree, so Lua can keep it even after the component goes
            "tree", sol::property([](const BehaviorTree& value) { return value.BTTree; }),
            "blackboard", sol::property([](BehaviorTree& value) { return value.blackboard; }),
            "has_blackboard", [](const BehaviorTree& value) { return static_cast<bool>(value.blackboard); });
        new_reflected_usertype<BoundingBox>(lua, "BoundingBox", sol::constructors<sol::types<>>());
        lua.new_usertype<CollisionShape>("CollisionShape", sol::constructors<sol::types<>>(),
            "vertices", [](const CollisionShape& value) { return sol::as_table(value.getVertices()); },
            "vertex_count", [](const CollisionShape& value) { return value.getVertices().size(); });
        lua["CollisionShape"]["from_vertices"] = [&lua](sol::table values) {
            std::vector<sf::Vector2f> vertices;
            for (const auto& pair : values) vertices.push_back(pair.second.as<sf::Vector2f>());
            return CollisionShape(std::move(vertices));
        };
        lua.new_usertype<Drawable>("DrawableComponent", sol::constructors<sol::types<>>(),
            "has_vertices", [](const Drawable& value) { return value.vertices.has_value(); },
            "has_texture", [](const Drawable& value) { return value.texture.has_value(); },
            "has_sprite", [](const Drawable& value) { return value.sprite.has_value(); },
            "glow", &Drawable::glow,
            // "tint" / "blink" effects in progress (seconds left, and how they look);
            // set tint_for or blink_for to start one from Lua
            "tint_for", &Drawable::tintFor,
            "tint_color", &Drawable::tintColor,
            "tint_glow", &Drawable::tintGlow,
            "blink_for", &Drawable::blinkFor,
            "blink_alpha", &Drawable::blinkAlpha,
            "blink_rate", &Drawable::blinkRate,
            "vertices", [](Drawable& value) -> sf::VertexArray* {
                return value.vertices ? &*value.vertices : nullptr;
            },
            "set_vertices", [](Drawable& value, const sf::VertexArray& vertices) { value.vertices = vertices; },
            "set_texture_from_file", [](Drawable& value, const std::string& path) {
                sf::Texture texture;
                if (!texture.loadFromFile(utility::modDataPath(path))) {
                    throw std::runtime_error("failed to load texture: " + path);
                }
                value.texture.emplace(std::move(texture));
            },
            "set_sprite", [](Drawable& value, const sf::Texture& texture, const sf::IntRect& rect, int frameCount) {
                value.sprite.emplace(texture, rect, frameCount, std::nullopt);
            },
            "sprite", [](Drawable& value) -> graphics::AnimatedSprite* {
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
        new_reflected_usertype_snake_case<HealthBar>(lua, "HealthBar", sol::constructors<sol::types<>>());
        lua.new_usertype<OBB2D>("OBB2D",
            sol::constructors<sol::types<const sf::FloatRect&>,
                              sol::types<sf::Vector2f, sf::Vector2f, sf::Angle>>(),
            "center", &OBB2D::center,
            "extents", &OBB2D::extents,
            "update_axes", &OBB2D::updateAxes);
        lua.new_usertype<Hitbox>("Hitbox", sol::constructors<sol::types<>>(),
            "rectangle_count", [](const Hitbox& value) { return value.rectangles.size(); },
            // a copy (a reference would point into the component); set_rectangle writes one
            "get_rectangle", [](const Hitbox& value, std::size_t index) -> OBB2D {
                if (index >= value.rectangles.size()) throw std::out_of_range("hitbox rectangle index out of range");
                return value.rectangles[index];
            },
            "set_rectangle", [](Hitbox& value, std::size_t index, const OBB2D& rectangle) {
                if (index >= value.rectangles.size()) throw std::out_of_range("hitbox rectangle index out of range");
                value.rectangles[index] = rectangle;
            },
            "add_rectangle", [](Hitbox& value, const OBB2D& rectangle) {
                value.rectangles.push_back(rectangle);
            },
            "clear", [](Hitbox& value) { value.rectangles.clear(); });
        // what an enemy's on_spawn / on_death / on_contact gets
        lua.new_usertype<EnemyContext>("EnemyContext", sol::no_constructor,
            "world", sol::property([](EnemyContext& context) -> World& { return context.world; }),
            "entity", sol::readonly_property([](const EnemyContext& context) { return context.entity; }),
            // on_death: who killed it (nil when unknown)
            "killer", sol::readonly_property([](const EnemyContext& context) {
                return context.killer == ecs::NullEntity ? std::nullopt : std::optional(context.killer);
            }),
            // on_contact: the ship it touched
            "ship", sol::readonly_property([](const EnemyContext& context) {
                return context.ship == ecs::NullEntity ? std::nullopt : std::optional(context.ship);
            }));
        // what a world:spawn_pickup on_collect gets
        lua.new_usertype<PickupContext>("PickupContext", sol::no_constructor,
            "world", sol::property([](PickupContext& context) -> World& { return context.world; }),
            "pickup", sol::readonly_property([](const PickupContext& context) { return context.pickup; }),
            "ship", sol::readonly_property([](const PickupContext& context) { return context.ship; }),
            "position", sol::readonly_property([](const PickupContext& context) { return context.position; }));
        // what an "on_damage" hook gets (enemies, the ship, ecs:set_on_damage)
        lua.new_usertype<DamageContext>("DamageContext", sol::no_constructor,
            "world", sol::property([](DamageContext& context) -> World& { return context.world; }),
            "entity", sol::readonly_property([](const DamageContext& context) { return context.entity; }),
            // what is about to land (return a number to take that much instead)
            "amount", sol::readonly_property([](const DamageContext& context) { return context.amount; }),
            "damage_type", sol::readonly_property([](const DamageContext& context) { return context.damageType; }),
            "critical", sol::readonly_property([](const DamageContext& context) { return context.critical; }),
            "source", sol::readonly_property([](const DamageContext& context) {
                return context.source == ecs::NullEntity ? std::nullopt : std::optional(context.source);
            }),
            // its health before this hit (return less than this to survive it)
            "health", sol::readonly_property([](const DamageContext& context) { return context.health; }));
        // what a ship "controller" function gets every step
        lua.new_usertype<ShipContext>("ShipContext", sol::no_constructor,
            "world", sol::property([](ShipContext& context) -> World& { return context.world; }),
            "entity", sol::readonly_property([](const ShipContext& context) { return context.entity; }),
            "delta_time", sol::readonly_property([](const ShipContext& context) { return context.deltaTime; }),
            // the built-in W/A/S/D handling, for controllers that add to it rather than replace it
            "fly_default", [](const ShipContext& context) {
                systems::flyWithKeyboard(context.world.getECS(), context.entity, context.deltaTime);
            },
            // the way the ship's nose points, length 1
            "forward", [](const ShipContext& context) {
                const auto* transform = context.world.getECS().tryGetComponent<Transform>(context.entity);
                return transform ? utility::angleToVector(transform->getRotation()) : sf::Vector2f{};
            });
        lua.new_usertype<Player>("Player", sol::constructors<sol::types<>>(),
            "thrust", &Player::thrust,
            "reverse_thrust", &Player::reverseThrust,
            "turn_rate", &Player::turnRate,
            "max_speed", &Player::maxSpeed);
        lua.new_usertype<graphics::AnimatedSprite>("AnimatedSprite", sol::no_constructor,
            "sprite", &graphics::AnimatedSprite::sprite,
            "rect", &graphics::AnimatedSprite::rect,
            "number_of_sprites", &graphics::AnimatedSprite::number_of_sprites,
            "frame_duration", &graphics::AnimatedSprite::frameDuration,
            "loop", &graphics::AnimatedSprite::loop,
            "finished", sol::readonly_property([](const graphics::AnimatedSprite& value) { return value.finished; }),
            "update", &graphics::AnimatedSprite::update,
            "create_instance", &graphics::AnimatedSprite::createInstance);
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
            "has_hit_entity", [](const Projectile& value, ecs::Entity entity) { return value.hitEntities.contains(entity); },
            "mark_hit_entity", [](Projectile& value, ecs::Entity entity) { value.hitEntities.insert(entity); },
            "clear_hit_entities", [](Projectile& value) { value.hitEntities.clear(); },
            // each target takes a projectile's damage once (a piercing one: every step it
            // is inside); clear it to let a kept (bouncing, returning) projectile hurt the
            // same target again
            "has_damaged_entity", [](const Projectile& value, ecs::Entity entity) {
                return value.damagedEntities.contains(entity);
            },
            "clear_damaged_entities", [](Projectile& value) { value.damagedEntities.clear(); });
        auto rigidbody = new_reflected_usertype<Rigidbody>(lua, "Rigidbody", sol::constructors<sol::types<>>());
        bind_reflected_methods(rigidbody); // body:steer(velocity), body:stop_steering()
        auto health = new_reflected_usertype_snake_case<Health>(
            lua, "Health", sol::constructors<sol::types<>>());
        bind_reflected_methods(health);
        lua.new_usertype<Scene>("SceneComponent", sol::constructors<sol::types<>>());
        lua.new_usertype<Transform>("Transform", sol::constructors<sol::types<>>(),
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
