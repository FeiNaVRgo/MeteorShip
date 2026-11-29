#ifndef METEORSHIP_LUA_GAME_BINDINGS_H
#define METEORSHIP_LUA_GAME_BINDINGS_H

#include "lua_reflection.h"

#include <optional>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

#include "Components/BehaviorTree.h"
#include "Components/BoundingBox.h"
#include "Components/CollisionShape.h"
#include "Components/Damage.h"
#include "Components/Drawable.h"
#include "Components/Enemy.h"
#include "Components/Health.h"
#include "Components/Hitbox.h"
#include "Components/Player.h"
#include "Components/Projectile.h"
#include "Components/Rigidbody.h"
#include "Components/Scene.h"
#include "Components/Transform.h"
#include "Components/TurretMountLayout.h"
#include "ECS/World.h"
#include "Events/EventHandling.h"
#include "Game.h"
#include "Inventory/Spell.h"
#include "SceneLogic/SceneManager.h"
#include "SceneLogic/Scenes/SceneBase.h"
#include "Utility/AssetManager.h"
#include "Utility/DataPath.h"
#include "Utility/LuaCall.h"
#include "Utility/LuaScripts.h"

namespace ms::scripting {
    template<typename T>
    auto make_event_subscriber() {
        return [](utility::EventHandling& handler, sol::protected_function callback) {
            auto connection = handler.bindToSignal<T>([callback = std::move(callback)](void* data) mutable {
                const T eventCopy = *static_cast<const T*>(data);
                (void)checkLuaResult(callback(eventCopy), "event callback");
            });
            // remembered by the script being run, so F5 can drop it before running the script again
            trackConnection(connection);
            return connection;
        };
    }

    template<typename... Events>
    void bind_event_subscribers(sol::usertype<utility::EventHandling>& event_handling) {
        ((event_handling["on_" + to_lua_snake_case(std::meta::identifier_of(^^Events))] =
              make_event_subscriber<Events>()), ...);
    }

    // What Lua gets from ecs:get_<name>(entity). It holds the entity, not a pointer:
    // every field access looks the component up again, so a script can never touch
    // memory that moved or was freed. If the entity or component is gone, the access
    // raises a Lua error (logged by the caller, see Utility/LuaCall.h).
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

    inline void lua_game_bind(sol::state& lua, Game& game) {
        using namespace components;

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
            sol::constructors<sol::types<>>(),
            "set_on_init", [](inventory::ProjectileModifierHook& hook, sol::protected_function callback) {
                hook.onInit = [callback = std::move(callback)](inventory::ModifierContext& context) mutable {
                    (void)checkLuaResult(callback(context), "on_init hook");
                };
            },
            "set_on_update", [](inventory::ProjectileModifierHook& hook, sol::protected_function callback) {
                hook.onUpdate = [callback = std::move(callback)](inventory::ModifierContext& context) mutable {
                    (void)checkLuaResult(callback(context), "on_update hook");
                };
            },
            "set_on_collision", [](inventory::ProjectileModifierHook& hook, sol::protected_function callback) {
                hook.onCollision = [callback = std::move(callback)](inventory::ModifierContext& context) mutable {
                    (void)checkLuaResult(callback(context), "on_collision hook");
                };
            },
            "set_on_death", [](inventory::ProjectileModifierHook& hook, sol::protected_function callback) {
                hook.onDeath = [callback = std::move(callback)](inventory::ModifierContext& context) mutable {
                    (void)checkLuaResult(callback(context), "on_death hook");
                };
            });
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
            "delta_time", &inventory::ModifierContext::deltaTime);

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
            "sprite", [](Drawable& value) -> utility::AnimatedSprite* {
                return value.sprite ? &*value.sprite : nullptr;
            });
        lua.new_usertype<Enemy>("Enemy", sol::constructors<sol::types<>>(),
            "contact_damage", &Enemy::contactDamage,
            "score_value", &Enemy::scoreValue);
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
        lua.new_usertype<Player>("Player", sol::constructors<sol::types<>>(),
            "thrust", &Player::thrust,
            "reverse_thrust", &Player::reverseThrust,
            "turn_rate", &Player::turnRate,
            "max_speed", &Player::maxSpeed);
        lua.new_usertype<utility::AnimatedSprite>("AnimatedSprite", sol::no_constructor,
            "sprite", &utility::AnimatedSprite::sprite,
            "rect", &utility::AnimatedSprite::rect,
            "number_of_sprites", &utility::AnimatedSprite::number_of_sprites,
            "frame_duration", &utility::AnimatedSprite::frameDuration,
            "loop", &utility::AnimatedSprite::loop,
            "finished", sol::readonly_property([](const utility::AnimatedSprite& value) { return value.finished; }),
            "update", &utility::AnimatedSprite::update,
            "create_instance", &utility::AnimatedSprite::createInstance);
        lua.new_usertype<Projectile>("Projectile", sol::constructors<sol::types<>>(),
            "owner", &Projectile::owner,
            "life_time", &Projectile::lifeTime,
            "age", &Projectile::age,
            "speed_multiplier", &Projectile::speedMultiplier,
            "friendly_fire", &Projectile::friendlyFire,
            "piercing", &Projectile::piercing,
            "penetrating", &Projectile::penetrating,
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
            "clear_hit_entities", [](Projectile& value) { value.hitEntities.clear(); });
        new_reflected_usertype<Rigidbody>(lua, "Rigidbody", sol::constructors<sol::types<>>());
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
                auto& body = ecs.getComponent<Rigidbody>(entity);
                body.steering = true;
                body.desiredVelocity = velocity;
            },
            "stop_steering", [](ecs::ECS& ecs, ecs::Entity entity) {
                if (ecs.hasComponent<Rigidbody>(entity)) ecs.getComponent<Rigidbody>(entity).steering = false;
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
        bind_component_access<TurretMountLayout>(lua, ecsType, "turret_mount_layout");
        bind_component_access<Projectile>(lua, ecsType, "projectile");
        bind_component_access<DamageAmount>(lua, ecsType, "damage_amount");
        bind_component_access<Health>(lua, ecsType, "health");
        bind_component_access<Scene>(lua, ecsType, "scene");

        new_reflected_view<Event::RemoveEntity>(lua, "RemoveEntityEvent");
        new_reflected_view<Event::CollisionDetected>(lua, "CollisionDetectedEvent");
        new_reflected_view<Event::HitDetected>(lua, "HitDetectedEvent");
        new_reflected_view<Event::EntityDied>(lua, "EntityDiedEvent");
        new_reflected_view<Event::PlayerDied>(lua, "PlayerDiedEvent");
        lua.new_usertype<Event>("Event", sol::no_constructor,
            "kind", [](const Event& value) {
                return std::visit([](const auto& event) -> std::string {
                    using T = std::decay_t<decltype(event)>;
                    if constexpr (std::is_same_v<T, Event::RemoveEntity>) return "remove_entity";
                    if constexpr (std::is_same_v<T, Event::CollisionDetected>) return "collision_detected";
                    if constexpr (std::is_same_v<T, Event::HitDetected>) return "hit_detected";
                    if constexpr (std::is_same_v<T, Event::EntityDied>) return "entity_died";
                    return "player_died";
                }, value.event_data);
            },
            "remove_entity", [](const Event& value) -> std::optional<Event::RemoveEntity> {
                if (const auto* event = std::get_if<Event::RemoveEntity>(&value.event_data)) return *event;
                return std::nullopt;
            },
            "collision_detected", [](const Event& value) -> std::optional<Event::CollisionDetected> {
                if (const auto* event = std::get_if<Event::CollisionDetected>(&value.event_data)) return *event;
                return std::nullopt;
            },
            "hit_detected", [](const Event& value) -> std::optional<Event::HitDetected> {
                if (const auto* event = std::get_if<Event::HitDetected>(&value.event_data)) return *event;
                return std::nullopt;
            });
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

        auto eventHandling = lua.new_usertype<utility::EventHandling>("EventHandling", sol::no_constructor);
        bind_event_subscribers<
            sf::Event::Closed, sf::Event::Resized, sf::Event::FocusLost, sf::Event::FocusGained,
            sf::Event::TextEntered, sf::Event::KeyPressed, sf::Event::KeyReleased,
            sf::Event::MouseWheelScrolled, sf::Event::MouseButtonPressed, sf::Event::MouseButtonReleased,
            sf::Event::MouseMoved, sf::Event::MouseMovedRaw, sf::Event::MouseEntered, sf::Event::MouseLeft,
            sf::Event::JoystickButtonPressed, sf::Event::JoystickButtonReleased, sf::Event::JoystickMoved,
            sf::Event::JoystickConnected, sf::Event::JoystickDisconnected, sf::Event::TouchBegan,
            sf::Event::TouchMoved, sf::Event::TouchEnded, sf::Event::SensorChanged,
            Event::RemoveEntity, Event::CollisionDetected, Event::HitDetected,
            Event::EntityDied, Event::PlayerDied>(eventHandling);

        lua.new_usertype<systems::Quadtree>("Quadtree", sol::no_constructor,
            "world_bounds", &systems::Quadtree::worldBounds,
            "insert", [](systems::Quadtree& tree, ecs::Entity entity, const sf::FloatRect& bounds) {
                tree.insert(entity, bounds);
            },
            "remove", [](systems::Quadtree& tree, ecs::Entity entity) { tree.remove(entity); },
            "update", [](systems::Quadtree& tree, ecs::Entity entity, const sf::FloatRect& bounds) {
                tree.update(entity, bounds);
            },
            "query", [](const systems::Quadtree& tree, const sf::FloatRect& bounds) {
                return sol::as_table(tree.query(bounds));
            },
            "query_radius", [](const systems::Quadtree& tree, float radius, const sf::Vector2f& point) {
                return sol::as_table(tree.query(radius, point));
            },
            "query_all", [](const systems::Quadtree& tree) { return sol::as_table(tree.queryAll()); },
            "clear", &systems::Quadtree::clear);
        lua.new_usertype<World>("World", sol::no_constructor,
            "game", sol::property(&World::getGame),
            "ecs", sol::property(&World::getECS),
            "quadtree", sol::property(&World::getQuadtree),
            "event_dispatcher", sol::property(&World::getEventDispatcher),
            "main_window", sol::property(&World::getMainWindow),
            "collision_detector", sol::property(&World::getCollisionDetector),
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
            "get_animated_sprite", [](utility::AssetManager& assets, const std::string& name) -> utility::AnimatedSprite& {
                const auto it = assets.spriteMap.find(name);
                if (it == assets.spriteMap.end()) throw std::runtime_error("unknown animated sprite asset: " + name);
                return it->second;
            });

        lua.new_usertype<Game>("Game", sol::no_constructor,
            "main_window", sol::property(&Game::getMainWindow),
            "event_handler", sol::property(&Game::getEventHandler),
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
        componentTypes["Health"] = lua.get<sol::object>("Health");
        componentTypes["Hitbox"] = lua.get<sol::object>("Hitbox");
        componentTypes["Player"] = lua.get<sol::object>("Player");
        componentTypes["Projectile"] = lua.get<sol::object>("Projectile");
        componentTypes["Rigidbody"] = lua.get<sol::object>("Rigidbody");
        componentTypes["Scene"] = lua.get<sol::object>("SceneComponent");
        componentTypes["Transform"] = lua.get<sol::object>("Transform");
        componentTypes["TurretMountLayout"] = lua.get<sol::object>("TurretMountLayout");

        auto gameEvents = lua.create_named_table("events");
        gameEvents["Event"] = lua.get<sol::object>("Event");
        gameEvents["RemoveEntity"] = lua.get<sol::object>("RemoveEntityEvent");
        gameEvents["CollisionDetected"] = lua.get<sol::object>("CollisionDetectedEvent");
        gameEvents["HitDetected"] = lua.get<sol::object>("HitDetectedEvent");
        gameEvents["EntityDied"] = lua.get<sol::object>("EntityDiedEvent");
        gameEvents["PlayerDied"] = lua.get<sol::object>("PlayerDiedEvent");

        // log.info / log.warn / log.error write to game.log like the engine does
        auto logTable = lua.create_named_table("log");
        logTable["info"] = [](const std::string& message) { logging::info("[lua] {}", message); };
        logTable["warn"] = [](const std::string& message) { logging::warn("[lua] {}", message); };
        logTable["error"] = [](const std::string& message) { logging::error("[lua] {}", message); };
        lua["game"] = &game;
    }
}

#endif // METEORSHIP_LUA_GAME_BINDINGS_H
