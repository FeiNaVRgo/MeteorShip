#include "ChunkSystem.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>

#include "Components/Enemy.h"
#include "Components/Health.h"
#include "Components/Pickup.h"
#include "Components/Rigidbody.h"
#include "Components/Transform.h"
#include "ECS/World.h"
#include "Scripting/ScriptManager.h"
#include "Utility/Log.h"
#include "Utility/Math.h"
#include "Utility/Timing.h"

namespace ms::systems {
    void ChunkContext::checkOpen(const char* what) const {
        if (!open) {
            throw std::runtime_error(std::string("chunk:") + what +
                                     ": the chunk's generation is over (use it only inside the generate function)");
        }
    }

    ecs::Entity ChunkContext::adopt(const ecs::Entity entity) const {
        checkOpen("adopt");
        return world->getChunks().adopt(world->getECS(), entity);
    }

    ChunkSystem::ChunkSystem(scripting::ScriptManager& scripts,
                             const std::vector<content::ChunkGeneratorDefinition>& generators)
        : scripts(scripts), generators(generators),
          generateHook([this](const ChunkCoord coord, Chunk& chunk) { generate(coord, chunk); }) {}

    void ChunkSystem::update(float) {
        auto& world = getWorld();
        auto& chunks = world.getChunks();
        if (!recipesSet) {
            chunks.setRecipes({
                .describe = &ChunkSystem::describe,
                .make = [this](const EntityRecipe& recipe, const ChunkCoord coord, const std::size_t index) {
                    return make(recipe, coord, index);
                },
            });
            recipesSet = true;
        }
        const auto view = chunks.getGrid().rangeOf(utility::visibleArea(world.getCamera()));
        lastUpdateSeconds = utility::measureSeconds([&] { chunks.update(world.getECS(), view, generateHook); });
    }

    std::optional<EntityRecipe> ChunkSystem::describe(ecs::ECS& ecs, const ecs::Entity entity) {
        const auto* transform = ecs.tryGetComponent<components::Transform>(entity);
        if (!transform) return std::nullopt;
        EntityRecipe recipe{.position = transform->getPosition(), .rotation = transform->getRotation().asDegrees()};
        if (const auto* body = ecs.tryGetComponent<components::Rigidbody>(entity)) recipe.velocity = body->velocity;

        if (const auto* enemy = ecs.tryGetComponent<components::Enemy>(entity)) {
            if (enemy->definitionId.empty()) return std::nullopt;
            recipe.kind = EntityRecipe::Kind::Enemy;
            recipe.id = enemy->definitionId;
            const auto* health = ecs.tryGetComponent<components::Health>(entity);
            if (!health || health->dead) return std::nullopt;
            recipe.health = health->current;
            return recipe;
        }
        // scrap that lies until collected, as chunk:spawn_scrap makes it; not a dropped
        // item, a script's pickup or scrap that runs out
        if (const auto* pickup = ecs.tryGetComponent<components::Pickup>(entity);
            pickup && pickup->scrap > 0 && !pickup->holdsItem() && !pickup->onCollect && !pickup->interact &&
            !pickup->taken && pickup->lifeLeft == components::Pickup::Forever) {
            recipe.kind = EntityRecipe::Kind::Scrap;
            recipe.value = pickup->scrap;
            return recipe;
        }
        return std::nullopt;
    }

    ecs::Entity ChunkSystem::make(const EntityRecipe& recipe, const ChunkCoord coord, const std::size_t index) {
        auto& world = getWorld();
        auto& ecs = world.getECS();
        // whatever making it rolls (and its on_spawn) draws from a stream of its own, so
        // loading a chunk doesn't change the run's other rolls
        const utility::ScopedRandomStream stream(utility::random(),
                                                 world.getChunks().seedOf(coord) + 0x9e3779b97f4a7c15ULL * (index + 1));
        ecs::Entity entity = ecs::NullEntity;
        switch (recipe.kind) {
            case EntityRecipe::Kind::Enemy: entity = world.spawnEnemy(recipe.id, recipe.position); break;
            case EntityRecipe::Kind::Scrap:
                entity = world.spawnScrap(recipe.value, recipe.position, components::Pickup::Forever);
                break;
        }
        if (!ecs.isEntityAlive(entity)) return ecs::NullEntity;
        if (auto* transform = ecs.tryGetComponent<components::Transform>(entity)) {
            transform->setPosition(recipe.position);
            transform->setRotation(sf::degrees(recipe.rotation));
        }
        if (auto* body = ecs.tryGetComponent<components::Rigidbody>(entity)) body->velocity = recipe.velocity;
        if (recipe.kind == EntityRecipe::Kind::Enemy) {
            if (auto* health = ecs.tryGetComponent<components::Health>(entity)) {
                health->current = std::clamp(recipe.health, 0.f, health->max);
            }
        }
        return entity;
    }

    scripting::LuaFunctionRef* ChunkSystem::functionOf(const content::ChunkGeneratorDefinition& generator) {
        auto found = functions.find(generator.id);
        if (found == functions.end()) {
            try {
                found = functions.emplace(generator.id, scripts.function(generator.script, generator.generate)).first;
            } catch (const std::exception& error) {
                logging::writeOnce<logging::Level::Error>("chunk generator load " + generator.id,
                                                          "Chunk generator '{}': {}", generator.id, error.what());
                return nullptr;
            }
        }
        return &found->second;
    }

    void ChunkSystem::generate(const ChunkCoord coord, Chunk& chunk) {
        auto& world = getWorld();
        auto& chunks = world.getChunks();
        utility::Random random(chunks.seedOf(coord));
        const int distance = chunks.distanceFromOrigin(coord);
        const auto* generator = pick(generators, distance, random);
        if (!generator) return;
        chunk.generator = generator->id;
        if (generator->generate.empty()) return;
        auto* function = functionOf(*generator);
        if (!function) return;

        // math.random and everything the spawned things roll draw from the chunk's own stream
        const utility::ScopedRandomStream stream(
            utility::random(), random.integer<std::uint64_t>(0, std::numeric_limits<std::uint64_t>::max()));
        // shared, so a script that keeps the context past the call can't reach freed memory
        const auto context = std::make_shared<ChunkContext>(ChunkContext{
            .world = &world,
            .coord = coord,
            .bounds = chunks.getGrid().boundsOf(coord),
            .generator = generator->id,
            .distance = distance,
        });
        (void)function->call("chunk generator '" + generator->id + "'", context);
        context->open = false;
    }
}
