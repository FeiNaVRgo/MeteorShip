#ifndef METEORSHIP_LUA_GAME_BINDINGS_H
#define METEORSHIP_LUA_GAME_BINDINGS_H

#include "lua_effects_bindings.h"
#include "lua_reflection.h"

#include <algorithm>
#include <optional>
#include <stdexcept>
#include <string>
#include <tuple>
#include <type_traits>
#include <vector>

#include "Components/BehaviorTree.h"
#include "Components/BoundingBox.h"
#include "Components/ChunkMember.h"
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
#include "Components/Light.h"
#include "Components/Transform.h"
#include "Components/TurretMountLayout.h"
#include "ECS/World.h"
#include "Events/EventBus.h"
#include "Game.h"
#include "Inventory/Spell.h"
#include "Inventory/Turret.h"
#include "SceneLogic/SceneManager.h"
#include "SceneLogic/Scenes/SceneBase.h"
#include "Systems/Health/Damage.h"
#include "Systems/Pickup/Pickups.h"
#include "Systems/Spatial/ChunkSystem.h"
#include "Systems/Player/PlayerSystem.h"
#include "Systems/Targeting.h"
#include "Utility/AssetManager.h"
#include "Utility/DataPath.h"
#include "Utility/Math.h"
#include "Utility/Random.h"
#include "Scripting/HookAnswer.h"
#include "Scripting/LuaCall.h"
#include "Scripting/LuaScripts.h"

namespace ms::scripting {
    template<typename T>
    auto make_event_subscriber() {
        return [](EventBus& bus, sol::protected_function callback) {
            auto connection = bus.subscribe<T>([callback = std::move(callback)](const T& event) mutable {
                const T eventCopy = event;
                (void)checkLuaResult(callback(eventCopy), "event callback");
            });
            // remembered by the script being run, so F5 can drop it before running the script again
            trackConnection(connection);
            return connection;
        };
    }

    // bus:on_<event_name>(callback) for every event type the bus carries
    template<typename... Events>
    void bind_event_subscribers(sol::usertype<EventBus>& bus, utility::TypeList<Events...>) {
        ((bus["on_" + to_lua_snake_case(utility::typeIdentifier<Events>())] = make_event_subscriber<Events>()), ...);
    }

    // What Lua gets from ecs:get_<name>(entity). It holds the entity, not a pointer:
    // every field access looks the component up again, so a script can never touch
    // memory that moved or was freed. If the entity or component is gone, the access
    // raises a Lua error (logged by the caller, see Scripting/LuaCall.h).
    template<typename T>
    struct ComponentRef {
        ecs::ECS* ecs = nullptr;
        ecs::Entity entity = ecs::NullEntity;

        [[nodiscard]] bool valid() const {
            return ecs != nullptr && ecs->isEntityAlive(entity) && ecs->hasComponent<T>(entity);
        }

        T& get() const {
            if (!valid()) {
                throw std::runtime_error("stale component reference: entity " + std::to_string(entity) +
                                         " no longer has this component");
            }
            return ecs->getComponent<T>(entity);
        }
    };

    namespace detail {
        // Small value types are handed to Lua as copies, so a script can't keep a
        // pointer into a component. Writing ref.velocity = v still works (it goes
        // through __newindex), but ref.velocity.x = 5 changes only the copy.
        inline sol::object copyIfValueType(sol::state_view lua, const sol::object& value) {
            if (value.get_type() == sol::type::userdata) {
                if (value.is<sf::Vector2f>()) return sol::make_object(lua, value.as<sf::Vector2f>());
                if (value.is<sf::FloatRect>()) return sol::make_object(lua, value.as<sf::FloatRect>());
                if (value.is<sf::Angle>()) return sol::make_object(lua, value.as<sf::Angle>());
            }
            return value;
        }
    }

    template<typename T>
    void bind_component_ref(sol::state& lua, const std::string& name) {
        using Ref = ComponentRef<T>;
        auto refType = lua.new_usertype<Ref>("ComponentRef_" + name, sol::no_constructor);
        refType["is_valid"] = &Ref::valid;
        refType["entity"] = sol::readonly_property([](const Ref& ref) { return ref.entity; });
        refType[sol::meta_function::index] =
            [](const Ref& ref, sol::object key, sol::this_state state) -> sol::object {
                sol::state_view view(state);
                sol::userdata target = sol::make_object(view, &ref.get()).template as<sol::userdata>();
                sol::object value = target[key];
                if (value.get_type() == sol::type::function) {
                    // a method: call it on the live component instead of on the proxy
                    auto method = value.as<sol::protected_function>();
                    return sol::make_object(view,
                        [ref, method](sol::variadic_args args, sol::this_state callState) mutable {
                            std::vector<sol::object> rest;
                            for (std::size_t index = 1; index < args.size(); ++index) {
                                rest.push_back(args.get<sol::object>(static_cast<int>(index)));
                            }
                            auto result = method(&ref.get(), sol::as_args(rest));
                            if (!result.valid()) {
                                const sol::error error = result;
                                throw std::runtime_error(error.what());
                            }
                            sol::variadic_results values;
                            for (auto&& item : result) values.push_back(item.template get<sol::object>());
                            (void)callState;
                            return values;
                        });
                }
                return detail::copyIfValueType(view, value);
            };
        refType[sol::meta_function::new_index] =
            [](const Ref& ref, sol::object key, sol::object value, sol::this_state state) {
                sol::state_view view(state);
                sol::userdata target = sol::make_object(view, &ref.get()).template as<sol::userdata>();
                target[key] = value;
            };
    }

    template<typename T>
    void bind_component_access(sol::state& lua, sol::usertype<ecs::ECS>& ecsType, const std::string& name) {
        using Ref = ComponentRef<T>;
        bind_component_ref<T>(lua, name);
        ecsType["add_" + name] = [](ecs::ECS& ecs, ecs::Entity entity) -> Ref {
            if (!ecs.isEntityAlive(entity)) throw std::runtime_error("add on a dead entity");
            (void)ecs.addComponent<T>(entity);
            return Ref{&ecs, entity};
        };
        ecsType["has_" + name] = [](ecs::ECS& ecs, ecs::Entity entity) {
            return ecs.hasComponent<T>(entity);
        };
        ecsType["get_" + name] = [name](ecs::ECS& ecs, ecs::Entity entity) -> Ref {
            if (!ecs.hasComponent<T>(entity)) {
                throw std::runtime_error("entity has no " + name + " component");
            }
            return Ref{&ecs, entity};
        };
        ecsType["remove_" + name] = [](ecs::ECS& ecs, ecs::Entity entity) {
            ecs.removeComponent<T>(entity);
        };
        ecsType["entities_with_" + name] = [](ecs::ECS& ecs) {
            std::vector<ecs::Entity> entities;
            ecs.forEach<T>([&entities](ecs::Entity entity, T&) {
                entities.push_back(entity);
            });
            return sol::as_table(entities);
        };
        // The entity list is copied first, so the callback may add or remove
        // components and entities. Entities that died during the loop are skipped.
        ecsType["for_each_" + name] = [name](ecs::ECS& ecs, sol::protected_function callback) {
            std::vector<ecs::Entity> entities;
            ecs.forEach<T>([&entities](ecs::Entity entity, T&) {
                entities.push_back(entity);
            });
            for (const auto entity : entities) {
                if (!ecs.hasComponent<T>(entity)) continue;
                const auto result = callback(entity, Ref{&ecs, entity});
                if (!result.valid()) {
                    const sol::error error = result;
                    throw std::runtime_error("for_each_" + name + " callback failed: " + error.what());
                }
            }
        };
    }

    // what world.chunks hands Lua: the chunk map, with the world's ecs at hand
    struct ChunksView {
        World* world;
    };

    inline void lua_game_bind(sol::state& lua, Game& game) {
        using namespace components;
        lua_effects_bind(lua, game); // the Light usertype and the effects table

        bind_reflected_enum<DamageType>(lua, "ComponentDamageType");
        bind_reflected_enum<inventory::TriggerType>(lua, "ProjectileTriggerType");
        bind_reflected_enum<inventory::FormationType>(lua, "SpellFormationType");

        new_reflected_usertype<DamageAmount>(lua, "DamageAmount", sol::constructors<sol::types<>>());
        lua["DamageAmount"]["DamageType"] = lua.get<sol::object>("ComponentDamageType");

        auto projectileStats = new_reflected_usertype_snake_case<inventory::ProjectileStats>(
            lua, "ProjectileStats", sol::constructors<sol::types<>>());
        lua["ProjectileStats"]["TriggerType"] = lua.get<sol::object>("ProjectileTriggerType");

        auto spellFormation = new_reflected_usertype_snake_case<inventory::SpellFormation>(
            lua, "SpellFormation",
            sol::constructors<sol::types<>, sol::types<inventory::FormationType>,
                              sol::types<inventory::FormationType, float>>());
        spellFormation["calculate_angles"] = [](const inventory::SpellFormation& formation, std::size_t count, float baseAngle) {
                return sol::as_table(formation.calculateAngles(count, baseAngle));
            };
        lua["SpellFormation"]["FormationType"] = lua.get<sol::object>("SpellFormationType");

        auto hookType = lua.new_usertype<inventory::ProjectileModifierHook>("ProjectileModifierHook",
                                                                            sol::constructors<sol::types<>>());
        // hook:set_on_init(fn), set_on_update, set_on_collision, set_on_death
        for (const auto& [hookName, slot] : inventory::ProjectileModifierHook::slots) {
            hookType["set_" + std::string(hookName)] =
                [slot, slotName = hookName, what = std::string(hookName) + " hook"](
                    inventory::ProjectileModifierHook& hook, sol::protected_function callback) {
                    hook.*slot = [callback = std::move(callback), slotName, what](
                                     inventory::ModifierContext& context) mutable {
                        const auto result = callback(context);
                        // some hooks answer (on_collision: keep / destroy, on_damage: an amount...)
                        if (checkLuaResult(result, what)) applyHookAnswer(slotName, result, context, what);
                    };
                };
        }
        bind_reflected_methods(hookType);

        lua.new_usertype<inventory::Spell>("Spell",
            sol::constructors<sol::types<>>(),
            "name", sol::property(&inventory::Spell::getName),
            "stats", sol::property([](inventory::Spell& spell) -> inventory::ProjectileStats& {
                return spell.getStats();
            }),
            "is_modifier", &inventory::Spell::isModifier,
            "is_multicast", &inventory::Spell::isMulticast,
            "is_projectile", &inventory::Spell::isProjectile,
            "is_utility", &inventory::Spell::isUtility,
            "has_trigger", &inventory::Spell::hasTrigger);
        lua.new_usertype<inventory::ShootableSpell>("ShootableSpell",
            sol::constructors<sol::types<>>(),
            "spell", &inventory::ShootableSpell::spell,
            "final_stats", &inventory::ShootableSpell::finalStats,
            "payload_formation", &inventory::ShootableSpell::payloadFormation,
            "payload_count", [](const inventory::ShootableSpell& value) { return value.payload.size(); },
            // payloads are shared between projectiles, so scripts get a copy
            "get_payload", [](const inventory::ShootableSpell& value, std::size_t index) -> inventory::ShootableSpell {
                if (index >= value.payload.size()) throw std::out_of_range("spell payload index out of range");
                return value.payload[index];
            },
            "add_payload", [](inventory::ShootableSpell& value, const inventory::ShootableSpell& payload) {
                value.payload.push_back(payload);
            });

        lua.new_usertype<inventory::ModifierContext>("ModifierContext", sol::no_constructor,
            "world", sol::property([](inventory::ModifierContext& context) -> World& { return context.world; }),
            "projectile_entity", &inventory::ModifierContext::projectileEntity,
            // nil when there is no target (spawn, update, expiry)
            "target_entity", sol::readonly_property([](const inventory::ModifierContext& context) {
                return context.targetEntity;
            }),
            "hit_normal", &inventory::ModifierContext::hitNormal,
            "delta_time", &inventory::ModifierContext::deltaTime,
            // on collision: whether the projectile survives so far (return "keep" / "destroy" to change it)
            "survives", sol::readonly_property([](const inventory::ModifierContext& context) {
                return context.survives;
            }),
            // can_hit: what the team rules say (return true / false to change it)
            "allowed", sol::readonly_property([](const inventory::ModifierContext& context) {
                return context.allowed;
            }),
            // on_damage: the damage about to land (return a number to change it), its type, a crit?
            "amount", sol::readonly_property([](const inventory::ModifierContext& context) { return context.amount; }),
            "damage_type", sol::readonly_property([](const inventory::ModifierContext& context) {
                return context.damageType;
            }),
            "critical", sol::readonly_property([](const inventory::ModifierContext& context) {
                return context.critical;
            }),
            // on_explode: the blast's reach in px (return false to deal its damage yourself)
            "radius", sol::readonly_property([](const inventory::ModifierContext& context) { return context.radius; }),
            // on_release: the heading its payload would leave around (return an angle to change it)
            "release_angle", sol::readonly_property([](const inventory::ModifierContext& context) {
                return context.releaseAngle;
            }));
        // what a utility spell's function receives when the spell is cast
        lua.new_usertype<inventory::CastContext>("CastContext", sol::no_constructor,
            "world", sol::property([](inventory::CastContext& context) -> World& { return context.world; }),
            "owner", sol::readonly_property([](const inventory::CastContext& context) { return context.owner; }),
            "origin", sol::readonly_property([](const inventory::CastContext& context) { return context.origin; }),
            "aim_angle", sol::readonly_property([](const inventory::CastContext& context) { return context.aimAngle; }));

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
            "tree", sol::property([](BehaviorTree& value) -> BT::Tree& { return value.BTTree; }),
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
            "get_rectangle", [](Hitbox& value, std::size_t index) -> OBB2D& {
                if (index >= value.rectangles.size()) throw std::out_of_range("hitbox rectangle index out of range");
                return value.rectangles[index];
            },
            "add_rectangle", [](Hitbox& value, const OBB2D& rectangle) {
                value.rectangles.push_back(rectangle);
            },
            "clear", [](Hitbox& value) { value.rectangles.clear(); });
        // what a turret's "spread_function" gets for each shot
        lua.new_usertype<inventory::SpreadContext>("SpreadContext", sol::no_constructor,
            "world", sol::property([](inventory::SpreadContext& context) -> World& { return context.world; }),
            "owner", sol::readonly_property([](const inventory::SpreadContext& context) { return context.owner; }),
            "aim_angle", sol::readonly_property([](const inventory::SpreadContext& context) { return context.aimAngle; }),
            "spread", sol::readonly_property([](const inventory::SpreadContext& context) {
                return context.spreadDegrees;
            }),
            "index", sol::readonly_property([](const inventory::SpreadContext& context) { return context.index; }),
            "count", sol::readonly_property([](const inventory::SpreadContext& context) { return context.count; }),
            "shot_number", sol::readonly_property([](const inventory::SpreadContext& context) {
                return context.shotNumber;
            }));
        // what a turret's "target" function gets
        lua.new_usertype<inventory::TargetContext>("TargetContext", sol::no_constructor,
            "world", sol::property([](inventory::TargetContext& context) -> World& { return context.world; }),
            "owner", sol::readonly_property([](const inventory::TargetContext& context) { return context.owner; }),
            "origin", sol::readonly_property([](const inventory::TargetContext& context) { return context.origin; }));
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
            "get_mount", [](TurretMountLayout& value, std::size_t index) -> sf::Vector2f& {
                if (index >= value.topLeftOffsets.size()) throw std::out_of_range("turret mount index out of range");
                return value.topLeftOffsets[index];
            },
            "add_mount", [](TurretMountLayout& value, const sf::Vector2f& offset) {
                value.topLeftOffsets.push_back(offset);
            },
            "clear", [](TurretMountLayout& value) { value.topLeftOffsets.clear(); });

        auto ecsType = lua.new_usertype<ecs::ECS>("ECS", sol::no_constructor,
            "create_entity", &ecs::ECS::createEntity,
            // removal is queued and happens at the same safe point as everything else
            "destroy_entity", [&game](ecs::ECS& ecs, ecs::Entity entity) {
                if (!ecs.isEntityAlive(entity)) return;
                if (const auto world = game.getCurrentWorld(); world && &world->getECS() == &ecs) {
                    world->getEventDispatcher().push(Event(Event::RemoveEntity{entity}));
                } else {
                    ecs.destroyEntity(entity);
                }
            },
            "is_entity_alive", &ecs::ECS::isEntityAlive,
            "alive_count", &ecs::ECS::getAliveCount,
            // AI movement: blend toward this velocity at the rigidbody's max_acceleration
            "steer", [](ecs::ECS& ecs, ecs::Entity entity, const sf::Vector2f& velocity) {
                if (!ecs.hasComponent<Rigidbody>(entity)) throw std::runtime_error("steer: entity has no rigidbody");
                ecs.getComponent<Rigidbody>(entity).steer(velocity);
            },
            // ecs:state(entity) -> a table kept for this entity until it is removed, for a
            // script's own per-entity values (a heading, a cooldown, a counter...)
            "state", [&game](ecs::ECS& ecs, ecs::Entity entity) {
                if (!ecs.isEntityAlive(entity)) throw std::runtime_error("state: the entity is gone");
                return game.getScripts().entityState(entity);
            },
            // ecs:set_on_damage(entity, function(context) ... end): runs before any damage lands
            // on it and may return the damage to take instead; nil removes it
            "set_on_damage", [](ecs::ECS& ecs, ecs::Entity entity, sol::optional<sol::protected_function> callback) {
                if (!ecs.isEntityAlive(entity)) throw std::runtime_error("set_on_damage: the entity is gone");
                if (!callback) {
                    ecs.removeComponent<OnDamage>(entity);
                    return;
                }
                auto hook = [callback = *callback](DamageContext& context) {
                    const auto result = callback(context);
                    if (!checkLuaResult(result, "on_damage (set_on_damage)")) return;
                    if (const auto amount = numberAnswer(result, "on_damage (set_on_damage)")) {
                        context.amount = std::max(0.f, *amount);
                    }
                };
                if (auto* existing = ecs.tryGetComponent<OnDamage>(entity)) existing->hook = std::move(hook);
                else ecs.addComponent<OnDamage>(entity, OnDamage{std::move(hook)});
            },
            "stop_steering", [](ecs::ECS& ecs, ecs::Entity entity) {
                if (ecs.hasComponent<Rigidbody>(entity)) ecs.getComponent<Rigidbody>(entity).stopSteering();
            },
            // ecs:damage(target, amount [, source [, damage_type]]) -> true when it landed.
            // The same path as a projectile hit (systems::dealDamage): the source (a
            // projectile counts as whoever fired it) is credited with the kill, and the
            // target flashes, plays its hit sound and triggers "hit". Prefer it to
            // health:apply_damage, which only changes the number.
            "damage", [&game](ecs::ECS& ecs, ecs::Entity target, float amount, sol::optional<ecs::Entity> source,
                              sol::optional<DamageType> type) {
                const auto world = game.getCurrentWorld();
                if (!world || &world->getECS() != &ecs) {
                    throw std::runtime_error("damage: only the running world's ecs can deal damage");
                }
                return systems::dealDamage(*world, target, {.amount = amount,
                                                            .source = source.value_or(ecs::NullEntity),
                                                            .type = type.value_or(DamageType::Projectile)});
            },
            "update", &ecs::ECS::update,
            "render", &ecs::ECS::render);
        bind_component_access<Rigidbody>(lua, ecsType, "rigidbody");
        bind_component_access<BoundingBox>(lua, ecsType, "bounding_box");
        bind_component_access<CollisionShape>(lua, ecsType, "collision_shape");
        bind_component_access<Hitbox>(lua, ecsType, "hitbox");
        bind_component_access<Transform>(lua, ecsType, "transform");
        bind_component_access<Drawable>(lua, ecsType, "drawable");
        bind_component_access<Player>(lua, ecsType, "player");
        bind_component_access<BehaviorTree>(lua, ecsType, "behavior_tree");
        bind_component_access<Enemy>(lua, ecsType, "enemy");
        bind_component_access<EnemyWeapons>(lua, ecsType, "enemy_weapons");
        bind_component_access<HealthBar>(lua, ecsType, "health_bar");
        bind_component_access<TurretMountLayout>(lua, ecsType, "turret_mount_layout");
        bind_component_access<Projectile>(lua, ecsType, "projectile");
        bind_component_access<DamageAmount>(lua, ecsType, "damage_amount");
        bind_component_access<Health>(lua, ecsType, "health");
        bind_component_access<Scene>(lua, ecsType, "scene");
        bind_component_access<Light>(lua, ecsType, "light");

        // every game event type as <Name>Event, and Event with kind() and one accessor per type
        auto gameEvents = lua.create_named_table("events");
        auto eventType = lua.new_usertype<Event>("Event", sol::no_constructor);
        eventType["kind"] = [](const Event& value) {
            return value.visit([]<typename T>(const T&) { return utility::toSnakeCase(utility::typeIdentifier<T>()); });
        };
        Event::Types::forEach([&]<typename T>() {
            bind_reflected_event<T>(lua, gameEvents);
            eventType[utility::toSnakeCase(utility::typeIdentifier<T>())] = [](const Event& value) -> std::optional<T> {
                if (const auto* event = value.getIf<T>()) return *event;
                return std::nullopt;
            };
        });
        gameEvents["Event"] = lua.get<sol::object>("Event");
        lua.new_usertype<EventDispatcher>("EventDispatcher", sol::no_constructor,
            "empty", &EventDispatcher::empty,
            "poll", &EventDispatcher::poll,
            "push_remove_entity", [](EventDispatcher& dispatcher, ecs::Entity entity) {
                dispatcher.push(Event(Event::RemoveEntity{entity}));
            },
            "push_collision_detected", [](EventDispatcher& dispatcher, ecs::Entity first,
                                           ecs::Entity second, const sf::Vector2f& normal, float penetration) {
                dispatcher.push(Event(Event::CollisionDetected{first, second, normal, penetration}));
            },
            "push_hit_detected", [](EventDispatcher& dispatcher, ecs::Entity first, ecs::Entity second) {
                dispatcher.push(Event(Event::HitDetected{first, second}));
            });
        lua.new_usertype<boost::signals2::connection>("EventConnection", sol::no_constructor,
            "connected", &boost::signals2::connection::connected,
            "disconnect", &boost::signals2::connection::disconnect);

        // the Lua name stays EventHandling (game.event_handler) so existing scripts keep working
        auto eventBus = lua.new_usertype<EventBus>("EventHandling", sol::no_constructor);
        bind_event_subscribers(eventBus, AllEventTypes{});

        // world.spatial: the chunks around the camera and their quadtrees (see CUSTOM_ENTITIES.md)
        lua.new_usertype<systems::SpatialIndex>("SpatialIndex", sol::no_constructor,
            "chunk_size", sol::property([](const systems::SpatialIndex& index) { return index.grid().size(); }),
            "active_bounds", sol::property(&systems::SpatialIndex::activeBounds),
            // the old quadtree's name for the indexed area
            "world_bounds", sol::property(&systems::SpatialIndex::activeBounds),
            "active_chunk_count", sol::property(&systems::SpatialIndex::activeCount),
            // index:chunk_of(position) -> x, y
            "chunk_of", [](const systems::SpatialIndex& index, const sf::Vector2f& position) {
                const auto chunk = index.grid().coordOf(position);
                return std::make_tuple(chunk.x, chunk.y);
            },
            "chunk_bounds", [](const systems::SpatialIndex& index, const int x, const int y) {
                return index.grid().boundsOf(systems::ChunkCoord{x, y});
            },
            "is_active", [](const systems::SpatialIndex& index, const sf::Vector2f& position) {
                return index.isActive(index.grid().coordOf(position));
            },
            "insert", [](systems::SpatialIndex& index, ecs::Entity entity, const sf::FloatRect& bounds) {
                index.insert(entity, bounds);
            },
            "remove", [](systems::SpatialIndex& index, ecs::Entity entity) { index.remove(entity); },
            "update", [](systems::SpatialIndex& index, ecs::Entity entity, const sf::FloatRect& bounds) {
                index.update(entity, bounds);
            },
            "query", [](const systems::SpatialIndex& index, const sf::FloatRect& bounds) {
                return sol::as_table(index.query(bounds));
            },
            "query_radius", [](const systems::SpatialIndex& index, float radius, const sf::Vector2f& point) {
                return sol::as_table(index.query(radius, point));
            },
            "query_all", [](const systems::SpatialIndex& index) { return sol::as_table(index.queryAll()); },
            "clear", &systems::SpatialIndex::clear);
        // world.chunks: which chunks are loaded and what they own (see CUSTOM_ENTITIES.md, Chunks)
        lua.new_usertype<ChunksView>("Chunks", sol::no_constructor,
            "chunk_size", sol::readonly_property([](const ChunksView& view) { return view.world->getChunks().getGrid().size(); }),
            "active_count", sol::readonly_property([](const ChunksView& view) {
                return view.world->getChunks().count(systems::ChunkState::Active);
            }),
            "loaded_count", sol::readonly_property([](const ChunksView& view) {
                return view.world->getChunks().count(systems::ChunkState::Loaded);
            }),
            "queued_count", sol::readonly_property([](const ChunksView& view) {
                return view.world->getChunks().count(systems::ChunkState::Queued);
            }),
            // chunks:state_at(position) -> "active", "loaded", "queued", or nil when unloaded
            "state_at", [](const ChunksView& view, const sf::Vector2f& position) -> std::optional<std::string> {
                const auto& chunks = view.world->getChunks();
                const auto state = chunks.stateOf(chunks.getGrid().coordOf(position));
                if (!state) return std::nullopt;
                return std::string(systems::nameOf(*state));
            },
            // chunks:generator_at(position) -> the id of the generator that filled it, or nil
            "generator_at", [](const ChunksView& view, const sf::Vector2f& position) -> std::optional<std::string> {
                const auto& chunks = view.world->getChunks();
                const auto* chunk = chunks.find(chunks.getGrid().coordOf(position));
                if (!chunk || chunk->generator.empty()) return std::nullopt;
                return chunk->generator;
            },
            // chunks:owner_of(entity) -> x, y of the chunk that owns it, or nil
            "owner_of", [](const ChunksView& view, const ecs::Entity entity, sol::this_state state) {
                sol::variadic_results results;
                const auto* member = view.world->getECS().tryGetComponent<components::ChunkMember>(entity);
                if (!member || member->released) {
                    results.push_back(sol::make_object(state, sol::lua_nil));
                } else {
                    results.push_back(sol::make_object(state, member->home.x));
                    results.push_back(sol::make_object(state, member->home.y));
                }
                return results;
            },
            // chunks:is_dormant(entity): frozen in a loaded chunk that isn't active
            "is_dormant", [](const ChunksView& view, const ecs::Entity entity) {
                return view.world->getECS().hasComponent<components::Dormant>(entity);
            });

        // what a chunk generator's function gets (see CUSTOM_ENTITIES.md, Chunk generators)
        using systems::ChunkContext;
        const auto adopted = [](const ChunkContext& chunk, const ecs::Entity entity) -> std::optional<ecs::Entity> {
            if (entity == ecs::NullEntity) return std::nullopt;
            const auto kept = chunk.adopt(entity);
            return kept == ecs::NullEntity ? std::nullopt : std::optional(kept);
        };
        lua.new_usertype<ChunkContext>("ChunkContext", sol::no_constructor,
            "x", sol::readonly_property([](const ChunkContext& chunk) { return chunk.coord.x; }),
            "y", sol::readonly_property([](const ChunkContext& chunk) { return chunk.coord.y; }),
            "bounds", sol::readonly_property([](const ChunkContext& chunk) { return chunk.bounds; }),
            "center", sol::readonly_property([](const ChunkContext& chunk) { return chunk.bounds.getCenter(); }),
            "size", sol::readonly_property([](const ChunkContext& chunk) { return chunk.bounds.size.x; }),
            "distance", sol::readonly_property([](const ChunkContext& chunk) { return chunk.distance; }),
            "generator", sol::readonly_property([](const ChunkContext& chunk) { return chunk.generator; }),
            "world", sol::readonly_property([](const ChunkContext& chunk) -> World& { return *chunk.world; }),
            // chunk:random_point([margin]) -> a point in the chunk at least margin px from its edges
            "random_point", [](const ChunkContext& chunk, const sol::optional<float> margin) {
                chunk.checkOpen("random_point");
                const auto& bounds = chunk.bounds;
                const float inset = std::clamp(margin.value_or(0.f), 0.f, bounds.size.x / 2.f - 1.f);
                auto& random = utility::random();
                return sf::Vector2f{random.uniform(bounds.position.x + inset, bounds.position.x + bounds.size.x - inset),
                                    random.uniform(bounds.position.y + inset, bounds.position.y + bounds.size.y - inset)};
            },
            // chunk:adopt(entity) -> the entity, now the chunk's; nil when the player already took this one
            "adopt", [adopted](const ChunkContext& chunk, const ecs::Entity entity) { return adopted(chunk, entity); },
            // chunk:spawn_enemy(id, position) -> the chunk's new enemy, or nil (taken already, unknown id)
            "spawn_enemy", [adopted](const ChunkContext& chunk, const std::string& id, const sf::Vector2f& position) {
                chunk.checkOpen("spawn_enemy");
                return adopted(chunk, chunk.world->spawnEnemy(id, position));
            },
            // chunk:spawn_scrap(value, position) -> scrap that stays until collected, or nil (taken already)
            "spawn_scrap", [adopted](const ChunkContext& chunk, const int value, const sf::Vector2f& position) {
                chunk.checkOpen("spawn_scrap");
                if (value <= 0) throw std::runtime_error("chunk:spawn_scrap: the value must be above 0");
                return adopted(chunk, chunk.world->spawnScrap(value, position, components::Pickup::Forever));
            });

        lua.new_usertype<World>("World", sol::no_constructor,
            "game", sol::property(&World::getGame),
            "ecs", sol::property(&World::getECS),
            "spatial", sol::property(sol::resolve<systems::SpatialIndex&()>(&World::getSpatialIndex)),
            // the old name, so existing scripts keep working
            "quadtree", sol::property(sol::resolve<systems::SpatialIndex&()>(&World::getSpatialIndex)),
            "chunks", sol::readonly_property([](World& world) { return ChunksView{&world}; }),
            "event_dispatcher", sol::property(&World::getEventDispatcher),
            "main_window", sol::property(&World::getMainWindow),
            "collision_detector", sol::property(&World::getCollisionDetector),
            // world:is_on_screen(position [, margin]): inside the camera's view, grown by
            // margin px on every side (negative shrinks it)
            // world:nearest_enemy(position [, on_screen_only = true]) -> the closest enemy, or nil
            "nearest_enemy", [](World& world, const sf::Vector2f& position, const sol::optional<bool> onScreenOnly) {
                const auto enemy = systems::nearestEnemy(world, position, onScreenOnly.value_or(true));
                return enemy == ecs::NullEntity ? std::nullopt : std::optional(enemy);
            },
            // world:spawn_pickup(sprite, position, on_collect [, {life, magnetic, scale, glow,
            // interact, label}]) -> the pickup. on_collect(context) runs when the ship flies
            // over it (with interact: when E is pressed next to it, under a "Press E to pick
            // up <label>" prompt); return false to leave it lying there (nothing, or true, takes it)
            "spawn_pickup", [](World& world, const std::string& sprite, const sf::Vector2f& position,
                               sol::protected_function onCollect, sol::optional<sol::table> options) {
                components::Pickup pickup;
                systems::PickupLook look;
                if (options) {
                    pickup.lifeLeft = options->get_or("life", pickup.lifeLeft);
                    pickup.magnetic = options->get_or("magnetic", pickup.magnetic);
                    look.scale = options->get_or("scale", look.scale);
                    look.glow = options->get_or("glow", look.glow);
                    pickup.interact = options->get_or("interact", pickup.interact);
                    pickup.label = options->get_or("label", pickup.label);
                }
                pickup.onCollect = [onCollect = std::move(onCollect)](PickupContext& context) {
                    const auto result = onCollect(context);
                    if (!checkLuaResult(result, "spawn_pickup on_collect")) return false;
                    return booleanAnswer(result, "spawn_pickup on_collect").value_or(true);
                };
                return systems::spawnPickup(world, position, sprite, std::move(pickup), look);
            },
            // world:spawn_enemy(id, position) -> the new enemy, or nil (unknown id, or it failed)
            "spawn_enemy", [](World& world, const std::string& id, const sf::Vector2f& position) {
                const auto enemy = world.spawnEnemy(id, position);
                return enemy == ecs::NullEntity ? std::nullopt : std::optional(enemy);
            },
            // world:spawn_scrap(value, position [, life]) -> scrap for the shop, gone after
            // life seconds (math.huge keeps it until it is collected)
            "spawn_scrap", [](World& world, const int value, const sf::Vector2f& position, const sol::optional<float> life) {
                if (value <= 0) throw std::runtime_error("spawn_scrap: the value must be above 0");
                const auto scrap = world.spawnScrap(value, position, life.value_or(components::Pickup{}.lifeLeft));
                return scrap == ecs::NullEntity ? std::nullopt : std::optional(scrap);
            },
            "is_on_screen", [](World& world, const sf::Vector2f& position, const sol::optional<float> margin) {
                auto area = utility::visibleArea(world.getCamera());
                const float grow = margin.value_or(0.f);
                area.position -= {grow, grow};
                area.size += {2.f * grow, 2.f * grow};
                return area.contains(position);
            },
            "update", &World::update);

        lua.new_usertype<scene_logic::scenes::SceneBase>("Scene", sol::no_constructor,
            "name", sol::property(&scene_logic::scenes::SceneBase::getName),
            "world", sol::property(&scene_logic::scenes::SceneBase::getWorld));
        lua.new_usertype<scene_logic::SceneManager>("SceneManager", sol::no_constructor,
            "change_scene", &scene_logic::SceneManager::changeScene,
            "current_scene", sol::property(&scene_logic::SceneManager::getCurrentScene));

        lua.new_usertype<utility::AssetManager>("AssetManager", sol::no_constructor,
            "load_assets", &utility::AssetManager::loadAssets,
            "get_texture", [](utility::AssetManager& assets, const std::string& name) -> sf::Texture& {
                const auto it = assets.textureMap.find(name);
                if (it == assets.textureMap.end()) throw std::runtime_error("unknown texture asset: " + name);
                return it->second;
            },
            "get_animated_sprite", [](utility::AssetManager& assets, const std::string& name) -> graphics::AnimatedSprite& {
                const auto it = assets.spriteMap.find(name);
                if (it == assets.spriteMap.end()) throw std::runtime_error("unknown animated sprite asset: " + name);
                return it->second;
            });

        // live post-processing knobs, e.g. game.render.bloom_intensity = 1.5 in the console
        lua.new_usertype<graphics::RenderPipeline::Settings>("RenderSettings", sol::no_constructor,
            "bloom", &graphics::RenderPipeline::Settings::bloom,
            "bloom_intensity", &graphics::RenderPipeline::Settings::bloomIntensity,
            "emissive_strength", &graphics::RenderPipeline::Settings::emissiveStrength,
            "vignette", &graphics::RenderPipeline::Settings::vignette,
            "lighting", &graphics::RenderPipeline::Settings::lighting,
            "ambient", &graphics::RenderPipeline::Settings::ambient,
            "ambient_color", &graphics::RenderPipeline::Settings::ambientColor,
            "scatter", &graphics::RenderPipeline::Settings::scatter,
            "background_light", &graphics::RenderPipeline::Settings::backgroundLight,
            "background_color", &graphics::RenderPipeline::Settings::backgroundColor,
            "glow_strength", &graphics::RenderPipeline::Settings::emissiveStrength,
            "normal_maps", &graphics::RenderPipeline::Settings::normalMaps,
            "normal_strength", &graphics::RenderPipeline::Settings::normalStrength,
            "light_height", &graphics::RenderPipeline::Settings::lightHeight,
            "sun_color", &graphics::RenderPipeline::Settings::sunColor,
            "sun_intensity", &graphics::RenderPipeline::Settings::sunIntensity,
            "sun_angle", &graphics::RenderPipeline::Settings::sunAngle,
            "sun_height", &graphics::RenderPipeline::Settings::sunHeight,
            "screen_effects", &graphics::RenderPipeline::Settings::screenEffects);

        lua.new_usertype<Game>("Game", sol::no_constructor,
            "render", sol::property([](Game& game) { return &game.getRenderPipeline().settings; }),
            "main_window", sol::property(&Game::getMainWindow),
            "event_handler", sol::property(&Game::getEvents),
            "asset_manager", sol::property(&Game::getAssetManager),
            "scene_manager", sol::property(&Game::getSceneManager),
            "world", sol::property(&Game::getCurrentWorld),
            "request_close", &Game::requestClose,
            "update", &Game::update);

        auto componentTypes = lua.create_named_table("components");
        componentTypes["BehaviorTree"] = lua.get<sol::object>("BehaviorTree");
        componentTypes["BoundingBox"] = lua.get<sol::object>("BoundingBox");
        componentTypes["CollisionShape"] = lua.get<sol::object>("CollisionShape");
        componentTypes["DamageAmount"] = lua.get<sol::object>("DamageAmount");
        componentTypes["Drawable"] = lua.get<sol::object>("DrawableComponent");
        componentTypes["Enemy"] = lua.get<sol::object>("Enemy");
        componentTypes["EnemyWeapons"] = lua.get<sol::object>("EnemyWeapons");
        componentTypes["Health"] = lua.get<sol::object>("Health");
        componentTypes["Hitbox"] = lua.get<sol::object>("Hitbox");
        componentTypes["Player"] = lua.get<sol::object>("Player");
        componentTypes["Projectile"] = lua.get<sol::object>("Projectile");
        componentTypes["Rigidbody"] = lua.get<sol::object>("Rigidbody");
        componentTypes["Scene"] = lua.get<sol::object>("SceneComponent");
        componentTypes["Transform"] = lua.get<sol::object>("Transform");
        componentTypes["Light"] = lua.get<sol::object>("Light");
        componentTypes["TurretMountLayout"] = lua.get<sol::object>("TurretMountLayout");


        // log.info / log.warn / log.error write to game.log like the engine does
        auto logTable = lua.create_named_table("log");
        logTable["info"] = [](const std::string& message) { logging::info("[lua] {}", message); };
        logTable["warn"] = [](const std::string& message) { logging::warn("[lua] {}", message); };
        logTable["error"] = [](const std::string& message) { logging::error("[lua] {}", message); };
        lua["game"] = &game;
    }
}

#endif // METEORSHIP_LUA_GAME_BINDINGS_H
