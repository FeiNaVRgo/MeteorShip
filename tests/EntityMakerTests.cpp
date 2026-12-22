// Making things by kind (EntityMakers): one maker per kind, whoever asks; a saved entity
// turned back into the recipe that makes it again; and the recipes the game writes for its
// own kinds (World/Spawners.h), whose names save files hold.

#include "TestFramework.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <boost/json.hpp>

#include "engine/ECS/ECS.h"
#include "engine/ECS/Recipe.h"
#include "engine/ECS/Transform.h"
#include "engine/Physics/Rigidbody.h"
#include "engine/Saves/SavedEntity.h"
#include "engine/Saves/Serialization.h"
#include "engine/Spatial/ChunkMap.h"
#include "engine/Spatial/ChunkMember.h"
#include "engine/Spatial/EntityMakers.h"
#include "game/Inventory/Pickup.h"
#include "game/Saves/RunState.h"
#include "game/World/Spawners.h"

using namespace ms;
using engine::spatial::EntityMaker;
using engine::spatial::EntityMakers;
using engine::spatial::EntityRecipe;

namespace {
    // what a "crate" holds: it can't be made without it (its dataOf reads it back)
    struct MS_COMPONENT_WITH(.save = true) Cargo {
        int amount = 0;
    };

    // Registers "crate", which notes every recipe it is asked for. Like scrap, it lands a
    // little off where it was asked for.
    void addCrates(EntityMakers& makers, engine::ecs::ECS& ecs, std::vector<EntityRecipe>& asked) {
        makers.add("crate", {
            .make = [&ecs, &asked](const EntityRecipe& recipe) {
                asked.push_back(recipe);
                if (!recipe.data.is_number()) return engine::ecs::NullEntity; // nothing to put in it
                const auto entity = ecs.createEntity();
                ecs.addComponent<engine::ecs::Transform>(entity).setPosition(recipe.position + sf::Vector2f(3.f, 3.f));
                ecs.addComponent<engine::physics::Rigidbody>(entity).velocity = recipe.velocity;
                ecs.addComponent<Cargo>(entity, Cargo{recipe.data.to_number<int>()});
                ecs.addComponent<engine::ecs::Recipe>(
                    entity, engine::ecs::Recipe{.kind = recipe.kind, .id = recipe.id, .seed = recipe.seed, .scale = recipe.scale});
                return entity;
            },
            .dataOf = [](const engine::saves::SavedEntity& saved) {
                const auto cargo = engine::saves::savedComponent<Cargo>(saved);
                return cargo ? boost::json::value(cargo->amount) : boost::json::value();
            }});
    }
}

TEST(a_recipe_is_made_by_its_kinds_maker) {
    engine::ecs::ECS ecs;
    EntityMakers makers;
    std::vector<EntityRecipe> asked;
    addCrates(makers, ecs, asked);
    int others = 0;
    makers.add("other", {.make = [&others](const EntityRecipe&) {
        ++others;
        return engine::ecs::NullEntity;
    }});
    CHECK(makers.has("crate") && makers.has("other") && !makers.has("barrel"));

    const auto crate = makers.make({.kind = "crate", .id = "ammo", .position = {10.f, 20.f}, .data = 5});
    CHECK(ecs.isEntityAlive(crate));
    CHECK(ecs.getComponent<Cargo>(crate).amount == 5);
    CHECK(asked.size() == 1 && asked[0].id == "ammo" && asked[0].position == sf::Vector2f(10.f, 20.f));
    CHECK(others == 0); // only its own maker was asked

    // a maker that can't, and a kind nothing makes: nothing, and nothing else is asked
    CHECK(makers.make({.kind = "crate", .id = "empty"}) == engine::ecs::NullEntity);
    CHECK(makers.make({.kind = "barrel"}) == engine::ecs::NullEntity);
    CHECK(makers.make({}) == engine::ecs::NullEntity);
    CHECK(asked.size() == 2 && others == 0);
}

TEST(a_kind_has_one_maker) {
    EntityMakers makers;
    const EntityMaker nothing{.make = [](const EntityRecipe&) { return engine::ecs::NullEntity; }};
    makers.add("crate", nothing);
    CHECK_THROWS((makers.add("crate", nothing), 0)); // there already
    CHECK_THROWS((makers.add("", nothing), 0));      // no name
    CHECK_THROWS((makers.add("barrel", {}), 0));     // no way to make it
    CHECK(makers.has("crate") && !makers.has("barrel") && !makers.has(""));
}

TEST(a_saved_entity_becomes_the_recipe_that_makes_it_again) {
    engine::ecs::ECS ecs;
    EntityMakers makers;
    std::vector<EntityRecipe> asked;
    addCrates(makers, ecs, asked);

    const auto entity = ecs.createEntity();
    auto& transform = ecs.addComponent<engine::ecs::Transform>(entity);
    transform.setPosition({-40.f, 7.5f});
    transform.setRotation(sf::degrees(30.f));
    auto& body = ecs.addComponent<engine::physics::Rigidbody>(entity);
    body.velocity = {4.f, -2.f};
    body.spin = 12.f;
    ecs.addComponent<Cargo>(entity, Cargo{9});
    constexpr std::uint64_t Seed = 0xfedc'ba98'7654'3210ULL; // past what a double or an int64 holds
    ecs.addComponent<engine::ecs::Recipe>(entity,
                                          engine::ecs::Recipe{.kind = "crate", .id = "ammo", .seed = Seed, .scale = 1.5f});
    const auto saved = engine::saves::saveEntity(ecs, entity);
    CHECK(saved.has_value());
    if (!saved) return;

    const auto recipe = makers.recipeOf(*saved);
    CHECK(recipe.kind == "crate" && recipe.id == "ammo");
    CHECK(recipe.position == sf::Vector2f(-40.f, 7.5f));
    CHECK(std::abs(recipe.rotation - 30.f) < 1e-3f);
    CHECK(recipe.velocity == sf::Vector2f(4.f, -2.f) && recipe.spin == 12.f);
    CHECK(recipe.scale == 1.5f && recipe.seed == Seed);
    CHECK(recipe.data == boost::json::value(9)); // dataOf

    // one that saved nothing but its recipe, of a kind nothing makes any more
    const auto bare = makers.recipeOf({.recipe = {.kind = "barrel", .id = "oil"}, .components = {}});
    CHECK(bare.kind == "barrel" && bare.id == "oil" && bare.position == sf::Vector2f{} && bare.data.is_null());
}

TEST(a_chunk_makes_what_it_saved_again_through_the_makers) {
    constexpr float Size = 100.f;
    engine::ecs::ECS ecs;
    engine::spatial::ChunkMap chunks{engine::spatial::ChunkGrid(Size)};
    chunks.reset(1, {0, 0});
    EntityMakers makers;
    std::vector<EntityRecipe> asked;
    addCrates(makers, ecs, asked);

    const engine::spatial::ChunkCoord home{1, 0};
    const sf::Vector2f where{150.f, 40.f};
    const engine::spatial::ChunkHooks hooks{
        .planSector = {},
        .generate = [&](const engine::spatial::ChunkCoord coord, engine::spatial::Chunk&) {
            if (coord != home) return;
            const auto crate = makers.make({.kind = "crate", .id = "ammo", .position = where, .data = 5});
            ecs.getComponent<engine::ecs::Transform>(crate).setPosition(where);
            chunks.addMember(ecs, crate, coord);
        },
        .leaving = {},
        .make = [&](const engine::saves::SavedEntity& saved, engine::spatial::ChunkCoord, std::size_t) {
            const auto made = makers.make(makers.recipeOf(saved));
            engine::saves::loadComponents(ecs, made, saved.components);
            return made;
        }};
    const auto viewAt = [](const int x) { return engine::spatial::ChunkRange{{x, 0}, {x, 0}}; };

    chunks.update(ecs, viewAt(0), hooks, 100);
    const auto before = engine::spatial::ChunkMap::membersOf(ecs, home);
    CHECK(before.size() == 1 && asked.size() == 1);
    if (before.size() != 1) return;
    ecs.getComponent<Cargo>(before[0]).amount = 2; // some of it was used

    chunks.update(ecs, viewAt(20), hooks, 100); // far away: stored as a recipe
    CHECK(!ecs.isEntityAlive(before[0]) && chunks.store().recipeCount() == 1);
    chunks.update(ecs, viewAt(0), hooks, 100);
    const auto after = engine::spatial::ChunkMap::membersOf(ecs, home);
    CHECK(after.size() == 1 && asked.size() == 2);
    if (after.size() != 1) return;
    CHECK(asked[1].data == boost::json::value(2)); // made from what it held when it was stored
    CHECK(ecs.getComponent<Cargo>(after[0]).amount == 2);
    // exactly where it was, though its maker scatters what it makes
    CHECK(ecs.getComponent<engine::ecs::Transform>(after[0]).getPosition() == where);
}

// Save files name these kinds. A change here means older runs lose what they name:
// write a migration (Saves/Migrations.cpp) first.
TEST(the_kinds_save_files_name_stay_the_same) {
    CHECK(world::recipe_kind::Enemy == "enemy");
    CHECK(world::recipe_kind::Scrap == "scrap");
    CHECK(world::recipe_kind::Body == "body");
    CHECK(world::recipe_kind::Item == "item");
}

TEST(the_games_recipes_say_what_to_make) {
    const auto enemy = world::enemyRecipe("scout", {1.f, 2.f});
    CHECK(enemy.kind == "enemy" && enemy.id == "scout" && enemy.position == sf::Vector2f(1.f, 2.f));

    const auto body = world::bodyRecipe("rock", {3.f, 4.f},
                                        {.scale = 2.f, .rotation = 45.f, .velocity = {5.f, 6.f}, .spin = 7.f, .seed = 8});
    CHECK(body.kind == "body" && body.id == "rock" && body.position == sf::Vector2f(3.f, 4.f));
    CHECK(body.scale == 2.f && body.rotation == 45.f && body.velocity == sf::Vector2f(5.f, 6.f));
    CHECK(body.spin == 7.f && body.seed == 8);

    const auto scrap = world::scrapRecipe({.value = 12, .life = 1.25f}, {});
    CHECK(scrap.kind == "scrap");
    CHECK(world::scrapOf(scrap.data).value == 12 && world::scrapOf(scrap.data).life == 1.25f);
    // lying for good is an infinite life
    const auto forever = world::scrapOf(world::scrapData({.value = 1, .life = inventory::Pickup::Forever}));
    CHECK(forever.value == 1 && forever.life == inventory::Pickup::Forever);
    // a recipe that says nothing of it: worth nothing
    CHECK(world::scrapOf({}).value == 0);
    CHECK(world::scrapOf(boost::json::value("gold")).value == 0);
}

TEST(a_held_item_goes_through_a_recipe_unchanged) {
    const saves::ItemSave spell{items::SpellSave{.id = "mend", .uses = 3}};
    const auto spellBack = engine::saves::decode<saves::ItemSave>(engine::saves::encode(spell));
    const auto* mend = spellBack.as<inventory::Spell>();
    CHECK(mend && mend->id == "mend" && mend->uses == 3 && !spellBack.as<inventory::Turret>());

    items::TurretSave held{.id = "repeater", .spells = {}, .manual = true, .mana = 41.3f};
    held.spells = {items::SpellSave{.id = "pulse_bolt", .uses = {}}, std::nullopt};
    const auto json = engine::saves::encode(saves::ItemSave{held});
    const auto turretBack = engine::saves::decode<saves::ItemSave>(json);
    const auto* repeater = turretBack.as<inventory::Turret>();
    CHECK(repeater != nullptr);
    if (!repeater) return;
    CHECK(repeater->id == "repeater" && repeater->manual && repeater->mana == 41.3f);
    CHECK(repeater->spells.size() == 2 && repeater->spells[0] && repeater->spells[0]->id == "pulse_bolt" &&
          !repeater->spells[0]->uses && !repeater->spells[1]);

    // only its own kind is written; older files have the others too, as null
    CHECK(json.as_object().size() == 1 && json.as_object().contains("turret"));
    const auto older = engine::saves::decode<saves::ItemSave>(boost::json::parse(R"({"spell": {"id": "mend"}, "turret": null})"));
    CHECK(older.as<inventory::Spell>() && older.as<inventory::Spell>()->id == "mend" && !older.as<inventory::Turret>());
}
