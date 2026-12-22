#ifndef METEORSHIP_RELICSHIP_H
#define METEORSHIP_RELICSHIP_H

// A ship in a bare world with the game's own relics and shape powers, from their files and
// scripts: what they do to it and to the enemies around it is the game's own damage and fire.
// Only effects.<anything> is made up: it counts, and shows nothing.

#include "TestFramework.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <SFML/Graphics/Texture.hpp>
#include <sol/sol.hpp>

#include "BareWorld.h"
#include "engine/Assets/AssetManager.h"
#include "engine/ECS/Transform.h"
#include "engine/Files/DataPath.h"
#include "engine/Files/Json.h"
#include "engine/Physics/MovementSystem.h"
#include "engine/Physics/Rigidbody.h"
#include "engine/Scripting/LuaComponents.h"
#include "engine/Scripting/ScriptManager.h"
#include "engine/Scripting/lua_sfml_bindings.h"
#include "game/Combat/Burning.h"
#include "game/Combat/BurningSystem.h"
#include "game/Combat/CombatEvents.h"
#include "game/Combat/DealDamage.h"
#include "game/Combat/Projectile.h"
#include "game/Combat/SlowSystem.h"
#include "game/Combat/Slowed.h"
#include "game/Content/Catalog.h"
#include "game/Content/DefinitionLoader.h"
#include "game/Drawing/TintSystem.h"
#include "game/Enemies/Enemy.h"
#include "game/Inventory/Inventory.h"
#include "game/Inventory/ItemInfo.h"
#include "game/Items/ItemTraits.h"
#include "game/Items/ItemTypes.h"
#include "game/Lua/TraitHooks.h"
#include "game/Pilots/lua_pilot_bindings.h"
#include "game/Ship/Drone.h"
#include "game/Ship/DroneSystem.h"
#include "game/Ship/TraitSystem.h"

namespace ms::test {
    // (a base of its own, before the world: BareWorld.h)
    struct GameScripts {
        engine::scripting::ScriptManager scripts;
        engine::assets::AssetManager assets;
    };

    struct RelicShip : GameScripts, BareWorld {
        sf::Texture blank;
        content::Catalog catalog;
        inventory::Inventory inventory;
        engine::ecs::Entity ship = makeShip();

        RelicShip() {
            engine::files::initDataRoot();
            auto& lua = scripts.state();
            engine::scripting::lua_sfml_bind(lua);
            auto ecsType = lua.new_usertype<engine::ecs::ECS>("ECS", sol::no_constructor);
            engine::scripting::lua_components_bind(lua, ecsType);
            pilots::lua_pilot_bind(lua);
            // as Lua/lua_ecs_bindings.cpp has them, which needs a running game
            ecsType["is_entity_alive"] = &engine::ecs::ECS::isEntityAlive;
            ecsType["state"] = [this](engine::ecs::ECS&, const engine::ecs::Entity entity) { return scripts.entityState(entity); };
            ecsType["damage"] = [this](engine::ecs::ECS&, const engine::ecs::Entity target, const float amount,
                                       const sol::optional<engine::ecs::Entity> source, const sol::optional<int> type) {
                return combat::dealDamage(world, target, {.amount = amount, .source = source.value_or(engine::ecs::NullEntity),
                                                          .type = static_cast<combat::DamageType>(type.value_or(0))});
            };
            ecsType["burn"] = [](engine::ecs::ECS& entities, const engine::ecs::Entity target, const float perSecond, const float seconds,
                                 const sol::optional<engine::ecs::Entity> source) {
                return combat::setOnFire(entities, target, perSecond, seconds, source.value_or(engine::ecs::NullEntity));
            };
            ecsType["slow"] = &combat::slowDown;
            auto types = lua.create_named_table("DamageType");
            types["Fire"] = static_cast<int>(combat::DamageType::Fire);
            types["Gravity"] = static_cast<int>(combat::DamageType::Gravity);
            types["Holy"] = static_cast<int>(combat::DamageType::Holy);
            types["Electric"] = static_cast<int>(combat::DamageType::Electric);
            types["Explosion"] = static_cast<int>(combat::DamageType::Explosion);
            lua.safe_script("shown = 0 effects = setmetatable({}, { __index = function() return function() shown = shown + 1 end end })");
            ecs.addComponent<engine::ecs::Transform>(ship);
            // (as far as it is on screen: everything up to 1000 px away)
            auto worldType = lua.new_usertype<engine::World>("World", sol::no_constructor);
            worldType["ecs"] = sol::property([](engine::World& of) -> engine::ecs::ECS& { return of.getECS(); });
            worldType["is_on_screen"] = [](engine::World&, const sf::Vector2f& at) { return at.length() <= 1000.f; };
            // the game's own bodies and chunks need a running game: what is opened is noted, and a
            // chunk is 1024 px from the middle on
            lua.safe_script("opened = ''");
            worldType["spawn_body"] = [&lua](engine::World&, const std::string& kind, const sf::Vector2f& at) {
                lua["opened"] = kind + " " + std::to_string(static_cast<int>(std::lround(at.x)));
            };
            lua.safe_script("chunks = { distance_at = function(self, at) return math.abs(at.x) // 1024 end }");
            worldType["chunks"] = sol::property([&lua](engine::World&) { return lua["chunks"].get<sol::table>(); });
            // the closest one on screen; and what is cast is noted with the damage it was given
            worldType["nearest_enemy"] = [this](engine::World&, const sf::Vector2f& from) -> std::optional<engine::ecs::Entity> {
                std::optional<engine::ecs::Entity> nearest;
                float least = 0.f;
                ecs.view<enemies::Enemy, engine::ecs::Transform>().each(
                    [&](const engine::ecs::Entity enemy, const enemies::Enemy&, const engine::ecs::Transform& transform) {
                        const float distance = (transform.getPosition() - from).length();
                        if (transform.getPosition().length() > 1000.f || (nearest && distance >= least)) return;
                        nearest = enemy;
                        least = distance;
                    });
                return nearest;
            };
            worldType["keep_drone"] = [](engine::World& of, const engine::ecs::Entity owner, const std::string& name, const std::string& sprite) {
                return ship::keepDrone(of, owner, name, sprite);
            };
            worldType["cast"] = [this](engine::World&, const std::string& spell, const engine::ecs::Entity owner, const sf::Vector2f& from,
                                       const sf::Vector2f&) {
                const auto shot = shotAt(from.x, owner);
                ecs.addComponent<combat::DamageAmount>(shot);
                castShots.emplace_back(spell, shot);
                return shot;
            };
            lua::bindDamageContext(lua);
            world.registerSystem<combat::SlowSystem>();
            world.registerSystem<ship::TraitSystem>();
            world.registerSystem<ship::DroneSystem>();
            world.registerSystem<engine::physics::MovementSystem>();
            world.registerSystem<combat::BurningSystem>();
            world.registerSystem<drawing::TintSystem>();
            const content::DefinitionLoader loader{scripts, assets};
            for (const auto& entry : std::filesystem::directory_iterator(engine::files::dataPath("assets/entities/relics"))) {
                const auto path = entry.path();
                const auto file = engine::files::json::readObjectFile(path, "relic");
                assets.spriteMap.try_emplace(std::string(file.at("icon").as_string()), blank, sf::IntRect({0, 0}, {14, 14}), 1, std::nullopt);
                loader.loadItem(catalog, inventory::ItemKind::Relic, engine::files::json::Reader(file, path.string()));
            }
        }

        // ---- its relics ----
        void take(const std::string& id) {
            const auto* relic = catalog.find(inventory::ItemKind::Relic, id);
            CHECK(relic != nullptr);
            if (relic) CHECK(inventory.store(*relic).has_value());
            wear(ship);
        }
        void wear(const engine::ecs::Entity whose) {
            ship::runChanges(world, whose, ship::setItemTraits(ecs, whose, items::traitsIn(inventory)));
        }
        // its card's numbers: "FIRE RATE +15%, HULL -10%"
        [[nodiscard]] std::string card(const std::string& id, const float strength = 1.f, const float growth = 0.f) const {
            const auto* relic = catalog.find(inventory::ItemKind::Relic, id);
            std::string text;
            if (!relic) return text;
            const auto info = items::ItemType<inventory::Relic>::describe(*relic->as<inventory::Relic>(), strength, growth);
            for (const auto& [label, value, better] : info.stats) {
                text += (text.empty() ? "" : ", ") + label + " " + value + (better ? "!" : "");
            }
            return text;
        }

        // ---- enemies ----
        engine::ecs::Entity enemyAt(const float x, const float hull = 30.f) {
            const auto enemy = ecs.createEntity();
            ecs.addComponent<enemies::Enemy>(enemy);
            ecs.addComponent<combat::Health>(enemy, combat::Health{.current = hull, .max = hull});
            ecs.addComponent<engine::ecs::Transform>(enemy).setPosition({x, 0.f});
            ecs.addComponent<engine::physics::Rigidbody>(enemy);
            return enemy;
        }
        // a shot of someone's, flying
        engine::ecs::Entity shotAt(const float x, const engine::ecs::Entity owner) {
            const auto shot = ecs.createEntity();
            ecs.addComponent<combat::Projectile>(shot, combat::Projectile{.owner = owner});
            ecs.addComponent<engine::ecs::Transform>(shot).setPosition({x, 0.f});
            ecs.addComponent<engine::physics::Rigidbody>(shot, engine::physics::Rigidbody{.velocity = {100.f, 0.f}});
            return shot;
        }
        // how much slower it is now: 0.3, 1 for frozen, 0 for not at all
        [[nodiscard]] float slowOf(const engine::ecs::Entity entity) {
            const auto* slowed = ecs.tryGetComponent<combat::Slowed>(entity);
            return slowed ? slowed->amount : 0.f;
        }
        // what of its health is left; 0 once it is gone
        [[nodiscard]] float hullOf(const engine::ecs::Entity enemy) {
            const auto* left = ecs.tryGetComponent<combat::Health>(enemy);
            return left ? left->current : 0.f;
        }
        // on_kill for that many, each at the middle (nothing with Health is added, so a reference
        // to the ship's stays good)
        void kill(const int times) {
            for (int kill = 0; kill < times; ++kill) {
                const auto victim = ecs.createEntity();
                ecs.addComponent<engine::ecs::Transform>(victim);
                ship::runTraits(world, ship, &ship::Trait::onKill, victim);
            }
        }
        // the enemies out of health die as they do in a run: on_kill while each is still there, then
        // it is gone; and so do those it takes with it. Returns how many.
        int bury() {
            int count = 0;
            for (bool any = true; any;) {
                any = false;
                std::vector<engine::ecs::Entity> dead;
                ecs.view<enemies::Enemy>().each([&](const engine::ecs::Entity enemy, const enemies::Enemy&) {
                    if (health(enemy).isDepleted() && !std::exchange(health(enemy).dead, true)) dead.push_back(enemy);
                });
                for (const auto enemy : dead) {
                    any = true;
                    ++count;
                    ship::runTraits(world, ship, &ship::Trait::onKill, enemy);
                    ecs.destroyEntity(enemy);
                }
            }
            return count;
        }
        // that much time goes by; returns how many died in it (bury)
        int goOn(const float seconds) {
            int count = 0;
            for (float left = seconds; left > 1e-3f; left -= 0.1f) {
                ecs.update(0.1f);
                count += bury();
            }
            return count;
        }
        // tells the traits of a hit on `target`, by one of `source`'s shots or by something else
        void tellOfHit(const engine::ecs::Entity target, const engine::ecs::Entity source, const bool byShot) {
            const auto shot = byShot ? ecs.createEntity() : engine::ecs::NullEntity;
            const combat::EntityDamaged event{.entity = target, .source = source, .projectile = shot, .amount = 1.f};
            ship::tellTraits(world, ship, engine::eventType<combat::EntityDamaged>(), &event);
        }

        std::vector<std::pair<std::string, engine::ecs::Entity>> castShots;
        // "drone_bolt 4 drone_bolt 4 "
        [[nodiscard]] std::string casts() {
            std::string text;
            for (const auto& [spell, shot] : castShots) {
                text += spell + " " + inventory::formatNumber(ecs.getComponent<combat::DamageAmount>(shot).amount) + " ";
            }
            return text;
        }

        [[nodiscard]] int shown() { return scripts.state()["shown"].get<int>(); }
    };
}

#endif //METEORSHIP_RELICSHIP_H
