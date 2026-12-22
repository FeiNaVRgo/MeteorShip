#ifndef METEORSHIP_SPAWNERS_H
#define METEORSHIP_SPAWNERS_H

// Making things by name: Lua's world:spawn_* and chunk:spawn_*, and the pieces a structure's
// plan lays out. Every kind of thing is made by the world's EntityMakers
// (engine/Spatial/EntityMakers.h), which the main scene fills and provides to its world, so
// the engine never needs to know what an enemy or scrap is. These write the recipes for the
// kinds the game has; in a world without makers (the menus' worlds) nothing is made.
//
// A new kind of thing: name it in recipe_kind, and register how it is made
// (EntityFactory::registerMakers, or like bodyMaker in World/Bodies.h).

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <boost/json/value.hpp>
#include <SFML/System/Vector2.hpp>

#include "engine/ECS/Entity.h"
#include "engine/ECS/Placement.h"
#include "engine/ECS/World.h"
#include "engine/Spatial/EntityMakers.h"
#include "engine/Spatial/EntityRecipe.h"

namespace ms::world {
    // The kinds of thing the game makes, as a recipe names them. Saved runs hold these
    // names (an ecs::Recipe's `kind`), so they can't change without a migration.
    namespace recipe_kind {
        inline constexpr std::string_view Enemy = "enemy"; // id: its definition
        inline constexpr std::string_view Scrap = "scrap"; // data: scrapData
        inline constexpr std::string_view Body = "body";   // id: its kind (bodies.define)
        inline constexpr std::string_view Item = "item";   // data: a saves::ItemSave
    }

    // ---- what a recipe of each kind says ----

    // what scrap is worth, and how many seconds it lies there (Pickup::Forever for good)
    struct ScrapData {
        int value = 0;
        float life = 0.f;
    };

    [[nodiscard]] inline boost::json::value scrapData(const ScrapData& scrap) {
        return {{"value", scrap.value}, {"life", static_cast<double>(scrap.life)}};
    }

    // the scrap a recipe's data says; worth nothing when it says none
    [[nodiscard]] inline ScrapData scrapOf(const boost::json::value& data) {
        const auto* object = data.if_object();
        const auto* value = object ? object->if_contains("value") : nullptr;
        const auto* life = object ? object->if_contains("life") : nullptr;
        return {.value = value && value->is_number() ? value->to_number<int>() : 0,
                .life = life && life->is_number() ? life->to_number<float>() : 0.f};
    }

    [[nodiscard]] inline engine::spatial::EntityRecipe enemyRecipe(std::string id, const sf::Vector2f position) {
        return {.kind = std::string(recipe_kind::Enemy), .id = std::move(id), .position = position};
    }

    [[nodiscard]] inline engine::spatial::EntityRecipe scrapRecipe(const ScrapData& scrap, const sf::Vector2f position) {
        return {.kind = std::string(recipe_kind::Scrap), .position = position, .data = scrapData(scrap)};
    }

    [[nodiscard]] inline engine::spatial::EntityRecipe bodyRecipe(std::string kind, const sf::Vector2f position,
                                                                  const engine::ecs::Placement& placement) {
        return {.kind = std::string(recipe_kind::Body), .id = std::move(kind), .position = position,
                .rotation = placement.rotation, .velocity = placement.velocity, .spin = placement.spin,
                .scale = placement.scale, .seed = placement.seed};
    }

    // ---- making them ----

    // Each makes it through the world's makers. NullEntity when the world has none, the id
    // is unknown, or making it failed.

    inline engine::ecs::Entity spawn(engine::World& world, const engine::spatial::EntityRecipe& recipe) {
        const auto* makers = world.getServices().find<engine::spatial::EntityMakers>();
        return makers ? makers->make(recipe) : engine::ecs::NullEntity;
    }

    // an enemy from its definition id
    inline engine::ecs::Entity spawnEnemy(engine::World& world, const std::string& id, const sf::Vector2f position) {
        return spawn(world, enemyRecipe(id, position));
    }

    // scrap worth `value`, lying for `life` seconds (Pickup::Forever for good), a little off `position`
    inline engine::ecs::Entity spawnScrap(engine::World& world, const int value, const sf::Vector2f position,
                                          const float life) {
        return spawn(world, scrapRecipe({.value = value, .life = life}, position));
    }

    // a body of a kind a Lua script defined (engine::ecs::Body)
    inline engine::ecs::Entity spawnBody(engine::World& world, const std::string& kind, const sf::Vector2f position,
                                         const engine::ecs::Placement& placement = {}) {
        return spawn(world, bodyRecipe(kind, position, placement));
    }

    // ---- loot ----

    // Rolls a loot table: not a kind of thing but a choice of several, at the tier the run is
    // at, so the main scene provides it on its own.
    struct LootSpawner {
        // what the table gives, lying around `position` for `life` seconds; `tier` in place
        // of the one the table works out
        std::function<std::vector<engine::ecs::Entity>(const std::string& table, sf::Vector2f position,
                                                       std::optional<int> tier, float life)> roll;
    };

    // Casts a spell by its id, without a turret (a drone, a relic): the main scene knows them all.
    struct SpellCaster {
        // the shot, for `owner`, from that point at `angle` (radians); NullEntity when that spell
        // makes none or isn't there
        std::function<engine::ecs::Entity(const std::string& spell, engine::ecs::Entity owner, sf::Vector2f from, float angle)> cast;
    };
    inline engine::ecs::Entity castSpellById(engine::World& world, const std::string& spell, const engine::ecs::Entity owner,
                                             const sf::Vector2f from, const float angle) {
        const auto* caster = world.getServices().find<SpellCaster>();
        return caster && caster->cast ? caster->cast(spell, owner, from, angle) : engine::ecs::NullEntity;
    }

    // nothing when the world has no LootSpawner, or the table is unknown
    inline std::vector<engine::ecs::Entity> spawnLoot(engine::World& world, const std::string& table,
                                                      const sf::Vector2f position, const std::optional<int> tier,
                                                      const float life) {
        const auto* loot = world.getServices().find<LootSpawner>();
        return loot && loot->roll ? loot->roll(table, position, tier, life) : std::vector<engine::ecs::Entity>{};
    }
}

#endif //METEORSHIP_SPAWNERS_H
