#include "ChunkSystem.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>

#include "Components/Enemy.h"
#include "Components/Health.h"
#include "Components/Obstacle.h"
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

    void StructurePlan::checkOpen(const char* what) const {
        if (!open) {
            throw std::runtime_error(std::string("plan:") + what +
                                     ": the structure's plan is over (use it only inside the plan function)");
        }
    }

    float StructurePlan::obstacleRadius(const std::string& id, const float scale) const {
        if (obstacles) {
            const auto found = std::ranges::find(*obstacles, id, &content::ObstacleDefinition::id);
            if (found != obstacles->end()) return found->radius * scale;
        }
        throw std::runtime_error("plan:obstacle: unknown obstacle '" + id + "'");
    }

    void StructurePlan::add(StructurePiece piece) const { structure->pieces.push_back(std::move(piece)); }

    namespace {
        // sectors are seeded like chunks, but from another stream: sector (1, 2) and chunk
        // (1, 2) must not roll the same
        constexpr std::uint64_t SectorSalt = 0x5ec7'0e5e'edc0'ffeeULL;

        std::uint64_t anySeed(utility::Random& random) {
            return random.integer<std::uint64_t>(0, std::numeric_limits<std::uint64_t>::max());
        }
    }

    ChunkSystem::ChunkSystem(scripting::ScriptManager& scripts,
                             const std::vector<content::ChunkGeneratorDefinition>& generators,
                             const std::vector<content::StructureDefinition>& structures,
                             const std::vector<content::ObstacleDefinition>& obstacles)
        : scripts(scripts), generators(generators), structures(structures), obstacles(obstacles),
          generateHook([this](const ChunkCoord coord, Chunk& chunk) { generate(coord, chunk); }),
          planHook([this](const SectorCoord coord, Sector& sector) { planSector(coord, sector); }) {}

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
        lastUpdateSeconds = utility::measureSeconds([&] {
            // every sector the unload ring reaches is planned before any chunk of it loads,
            // so its structures' groups are there before their chunks are queued
            auto& sectors = world.getSectors();
            const auto& rings = chunks.getRings();
            const int reach = std::max({rings.active, rings.load, rings.unload});
            for (const auto coord : sectors.planAround(view.grown(reach), planHook)) {
                for (const auto& structure : sectors.find(coord)->structures) {
                    if (structure.footprint.count() > 1 && !chunks.addGroup(structure.footprint)) {
                        logging::writeOnce<logging::Level::Warn>(
                            "structure group " + structure.id,
                            "Structure '{}' covers chunks another group has; it won't load as one", structure.id);
                    }
                }
            }
            chunks.update(world.getECS(), view, generateHook);
        });
    }

    void ChunkSystem::planSector(const SectorCoord coord, Sector& sector) {
        auto& world = getWorld();
        const auto& chunks = world.getChunks();
        const auto& sectors = world.getSectors();
        utility::Random random(chunks.seedOf(coord) ^ SectorSalt);
        const auto area = sectors.centerAreaOf(coord);
        const sf::Vector2f center{random.uniform(area.position.x, area.position.x + area.size.x),
                                  random.uniform(area.position.y, area.position.y + area.size.y)};
        const int distance = chunks.distanceFromOrigin(chunks.getGrid().coordOf(center));
        const auto* definition = pick(structures, distance, random);
        if (!definition || definition->plan.empty()) return;
        auto* function = planOf(*definition);
        if (!function) return;

        Structure structure{.id = definition->id, .center = center, .distance = distance};
        // math.random and the seeds of the pieces draw from the sector's own stream
        const utility::ScopedRandomStream stream(utility::random(), anySeed(random));
        // what surely fits whatever chunk the centre is in: the reach in whole chunks
        const float reach = static_cast<float>(SectorMap::StructureReach) * chunks.getGrid().size();
        const auto context = std::make_shared<StructurePlan>(
            StructurePlan{.structure = &structure, .obstacles = &obstacles, .reach = reach});
        (void)function->call("structure plan '" + definition->id + "'", context);
        context->open = false;
        if (!structure.pieces.empty()) sector.structures.push_back(std::move(structure));
    }

    void ChunkSystem::spawnPiece(const StructurePiece& piece) {
        auto& world = getWorld();
        auto& ecs = world.getECS();
        ecs::Entity entity = ecs::NullEntity;
        switch (piece.kind) {
            case StructurePiece::Kind::Obstacle:
                entity = world.spawnObstacle(piece.id, piece.position,
                                             {.scale = piece.scale, .rotation = piece.rotation,
                                              .velocity = piece.velocity, .spin = piece.spin, .seed = piece.seed});
                break;
            case StructurePiece::Kind::Enemy: entity = world.spawnEnemy(piece.id, piece.position); break;
            case StructurePiece::Kind::Scrap:
                entity = world.spawnScrap(piece.value, piece.position, components::Pickup::Forever);
                // exactly where the plan put it
                if (auto* transform = ecs.tryGetComponent<components::Transform>(entity)) {
                    transform->setPosition(piece.position);
                }
                break;
        }
        if (ecs.isEntityAlive(entity)) (void)world.getChunks().adopt(ecs, entity);
    }

    std::optional<EntityRecipe> ChunkSystem::describe(ecs::ECS& ecs, const ecs::Entity entity) {
        const auto* transform = ecs.tryGetComponent<components::Transform>(entity);
        if (!transform) return std::nullopt;
        EntityRecipe recipe{.position = transform->getPosition(), .rotation = transform->getRotation().asDegrees()};
        if (const auto* body = ecs.tryGetComponent<components::Rigidbody>(entity)) {
            recipe.velocity = body->velocity;
            recipe.spin = body->spin;
        }
        if (const auto* obstacle = ecs.tryGetComponent<components::Obstacle>(entity)) {
            if (obstacle->definitionId.empty()) return std::nullopt;
            recipe.kind = EntityRecipe::Kind::Obstacle;
            recipe.id = obstacle->definitionId;
            recipe.scale = obstacle->scale;
            recipe.seed = obstacle->seed;
            if (const auto* health = ecs.tryGetComponent<components::Health>(entity)) {
                if (health->dead) return std::nullopt;
                recipe.health = health->current;
            }
            return recipe;
        }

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
            case EntityRecipe::Kind::Obstacle:
                entity = world.spawnObstacle(recipe.id, recipe.position,
                                             {.scale = recipe.scale, .rotation = recipe.rotation,
                                              .velocity = recipe.velocity, .spin = recipe.spin, .seed = recipe.seed});
                break;
        }
        if (!ecs.isEntityAlive(entity)) return ecs::NullEntity;
        if (auto* transform = ecs.tryGetComponent<components::Transform>(entity)) {
            transform->setPosition(recipe.position);
            transform->setRotation(sf::degrees(recipe.rotation));
        }
        if (auto* body = ecs.tryGetComponent<components::Rigidbody>(entity)) {
            body->velocity = recipe.velocity;
            body->spin = recipe.spin;
        }
        if (recipe.kind != EntityRecipe::Kind::Scrap) {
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

    scripting::LuaFunctionRef* ChunkSystem::planOf(const content::StructureDefinition& structure) {
        auto found = plans.find(structure.id);
        if (found == plans.end()) {
            try {
                found = plans.emplace(structure.id, scripts.function(structure.script, structure.plan)).first;
            } catch (const std::exception& error) {
                logging::writeOnce<logging::Level::Error>("structure plan load " + structure.id,
                                                          "Structure '{}': {}", structure.id, error.what());
                return nullptr;
            }
        }
        return &found->second;
    }

    void ChunkSystem::generate(const ChunkCoord coord, Chunk& chunk) {
        auto& world = getWorld();
        auto& chunks = world.getChunks();
        utility::Random random(chunks.seedOf(coord));
        // a chunk a structure covers holds its pieces, and nothing a generator would add
        if (const auto* structure = world.getSectors().structureAt(coord)) {
            chunk.generator = structure->id;
            const utility::ScopedRandomStream stream(utility::random(), anySeed(random));
            const auto& grid = chunks.getGrid();
            for (const auto& piece : structure->pieces) {
                if (grid.coordOf(piece.position) == coord) spawnPiece(piece);
            }
            return;
        }
        const int distance = chunks.distanceFromOrigin(coord);
        const auto* generator = pick(generators, distance, random);
        if (!generator) return;
        chunk.generator = generator->id;
        if (generator->generate.empty()) return;
        auto* function = functionOf(*generator);
        if (!function) return;

        // math.random and everything the spawned things roll draw from the chunk's own stream
        const utility::ScopedRandomStream stream(utility::random(), anySeed(random));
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
