#include "game/World/ChunkContent.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "game/Enemies/Enemy.h"
#include "game/Combat/Health.h"
#include "engine/ECS/Body.h"
#include "game/Inventory/Pickup.h"
#include "engine/Physics/Rigidbody.h"
#include "engine/ECS/Transform.h"
#include "engine/ECS/World.h"
#include "game/World/Spawners.h"
#include "engine/Scripting/LuaScripts.h"
#include "engine/Scripting/ScriptManager.h"
#include "engine/Spatial/ChunkMap.h"
#include "engine/Spatial/SectorMap.h"
#include "engine/Core/Log.h"
#include "engine/Core/Reflection.h"

namespace ms::world {
    std::string recipeKindName(const RecipeKind kind) { return engine::core::enumName(kind); }

    std::optional<RecipeKind> recipeKindOf(const std::string_view name) {
        return engine::core::enumFromName<RecipeKind>(name);
    }

    void ChunkContext::checkOpen(const char* what) const {
        if (!open) {
            throw std::runtime_error(std::string("chunk:") + what +
                                     ": the chunk's generation is over (use it only inside the generate function)");
        }
    }

    engine::ecs::Entity ChunkContext::addMember(const engine::ecs::Entity entity) const {
        checkOpen("adopt"); // its Lua name
        (void)world->getChunks().addMember(world->getECS(), entity, coord);
        return entity;
    }

    void StructurePlan::checkOpen(const char* what) const {
        if (!open) {
            throw std::runtime_error(std::string("plan:") + what +
                                     ": the structure's plan is over (use it only inside the plan function)");
        }
    }

    void StructurePlan::add(engine::spatial::StructurePiece piece) const { structure->pieces.push_back(std::move(piece)); }

    std::optional<engine::spatial::EntityRecipe> describeForUnload(engine::ecs::ECS& ecs, const engine::ecs::Entity entity) {
        const auto* transform = ecs.tryGetComponent<engine::ecs::Transform>(entity);
        if (!transform) return std::nullopt;
        engine::spatial::EntityRecipe recipe{.position = transform->getPosition(), .rotation = transform->getRotation().asDegrees()};
        if (const auto* body = ecs.tryGetComponent<engine::physics::Rigidbody>(entity)) {
            recipe.velocity = body->velocity;
            recipe.spin = body->spin;
        }
        if (const auto* body = ecs.tryGetComponent<engine::ecs::Body>(entity)) {
            if (body->kind.empty() || body->keepWhole) return std::nullopt;
            recipe.kind = recipeKindName(RecipeKind::Body);
            recipe.id = body->kind;
            recipe.scale = body->scale;
            recipe.seed = body->seed;
            if (const auto* health = ecs.tryGetComponent<combat::Health>(entity)) {
                if (health->dead) return std::nullopt;
                recipe.data = health->current;
            }
            return recipe;
        }

        if (const auto* enemy = ecs.tryGetComponent<enemies::Enemy>(entity)) {
            if (enemy->definitionId.empty()) return std::nullopt;
            recipe.kind = recipeKindName(RecipeKind::Enemy);
            recipe.id = enemy->definitionId;
            const auto* health = ecs.tryGetComponent<combat::Health>(entity);
            if (!health || health->dead) return std::nullopt;
            recipe.data = health->current;
            return recipe;
        }
        // scrap that lies until collected, as chunk:spawn_scrap makes it; not a dropped
        // item, a script's pickup or scrap that runs out
        if (const auto* pickup = ecs.tryGetComponent<inventory::Pickup>(entity);
            pickup && pickup->scrap > 0 && !pickup->holdsItem() && !pickup->onCollect && !pickup->interact &&
            !pickup->taken && pickup->lifeLeft == inventory::Pickup::Forever) {
            recipe.kind = recipeKindName(RecipeKind::Scrap);
            recipe.data = pickup->scrap;
            return recipe;
        }
        return std::nullopt;
    }

    namespace {
        // sectors are seeded like chunks, but from another stream: sector (1, 2) and chunk
        // (1, 2) must not roll the same
        constexpr std::uint64_t SectorSalt = 0x5ec7'0e5e'edc0'ffeeULL;

        std::uint64_t anySeed(engine::core::Random& random) {
            return random.integer<std::uint64_t>(0, std::numeric_limits<std::uint64_t>::max());
        }

        // What chunkHooks() hands out: its hooks call these. They share it, so it lives as
        // long as the last of them.
        class ChunkContent {
            engine::World& world;
            engine::scripting::ScriptManager& scripts;
            const std::vector<content::ChunkGeneratorDefinition>& generators;
            const std::vector<content::StructureDefinition>& structures;
            std::function<engine::ecs::Entity(const engine::spatial::EntityRecipe&)> makeItem;
            std::unordered_map<std::string, engine::scripting::LuaFunctionRef> functions; // by generator id
            std::unordered_map<std::string, engine::scripting::LuaFunctionRef> plans;     // by structure id

            // one of a structure's pieces, a member of the chunk being generated
            void spawnPiece(const engine::spatial::StructurePiece& piece, engine::spatial::ChunkCoord coord);
            engine::scripting::LuaFunctionRef* functionOf(const content::ChunkGeneratorDefinition& generator);
            engine::scripting::LuaFunctionRef* planOf(const content::StructureDefinition& structure);

        public:
            ChunkContent(engine::World& world, engine::scripting::ScriptManager& scripts,
                         const std::vector<content::ChunkGeneratorDefinition>& generators,
                         const std::vector<content::StructureDefinition>& structures,
                         std::function<engine::ecs::Entity(const engine::spatial::EntityRecipe&)> makeItem)
                : world(world), scripts(scripts), generators(generators), structures(structures),
                  makeItem(std::move(makeItem)) {}

            // ChunkHooks::planSector, generate and make (see chunkHooks)
            void planSector(engine::spatial::SectorCoord coord, engine::spatial::Sector& sector);
            void generate(engine::spatial::ChunkCoord coord, engine::spatial::Chunk& chunk);
            // an enemy, a body, scrap or (a saved run's) item made again from its recipe, in a
            // random stream of its own
            engine::ecs::Entity make(const engine::spatial::EntityRecipe& recipe, engine::spatial::ChunkCoord coord,
                                     std::size_t index);
        };

        void ChunkContent::planSector(const engine::spatial::SectorCoord coord, engine::spatial::Sector& sector) {
            const auto& chunks = world.getChunks();
            const auto& sectors = world.getSectors();
            engine::core::Random random(chunks.seedOf(coord) ^ SectorSalt);
            const auto area = sectors.centerAreaOf(coord);
            const sf::Vector2f center{random.uniform(area.position.x, area.position.x + area.size.x),
                                      random.uniform(area.position.y, area.position.y + area.size.y)};
            const int distance = chunks.distanceFromOrigin(chunks.getGrid().coordOf(center));
            const auto* definition = pickByWeight(structures, distance, random);
            if (!definition || definition->plan.empty()) return;
            auto* function = planOf(*definition);
            if (!function) return;

            engine::spatial::Structure structure{.id = definition->id, .center = center, .distance = distance};
            // math.random and the seeds of the pieces draw from the sector's own stream
            const engine::core::ScopedRandomStream stream(engine::core::random(), anySeed(random));
            // what surely fits whatever chunk the centre is in: the reach in whole chunks
            const float reach = static_cast<float>(sectors.getStructureReach()) * chunks.getGrid().size();
            const auto context = std::make_shared<StructurePlan>(
                StructurePlan{.structure = &structure, .reach = reach});
            (void)function->call("structure plan '" + definition->id + "'", context);
            context->open = false;
            if (!structure.pieces.empty()) sector.structures.push_back(std::move(structure));
        }

        void ChunkContent::spawnPiece(const engine::spatial::StructurePiece& piece, const engine::spatial::ChunkCoord coord) {
            auto& ecs = world.getECS();
            engine::ecs::Entity entity = engine::ecs::NullEntity;
            const auto kind = recipeKindOf(piece.kind);
            if (!kind) {
                engine::log::writeOnce<engine::log::Level::Warn>("structure piece " + piece.kind,
                                                                 "A structure has a piece of unknown kind '{}'; it is left out",
                                                                 piece.kind);
                return;
            }
            switch (*kind) {
                case RecipeKind::Body:
                    entity = spawnBody(world, piece.id, piece.position,
                                       {.scale = piece.scale, .rotation = piece.rotation,
                                        .velocity = piece.velocity, .spin = piece.spin, .seed = piece.seed});
                    break;
                case RecipeKind::Enemy: entity = spawnEnemy(world, piece.id, piece.position); break;
                case RecipeKind::Scrap:
                    entity = spawnScrap(world, piece.data.is_number() ? piece.data.to_number<int>() : 0, piece.position,
                                        inventory::Pickup::Forever);
                    // exactly where the plan put it
                    if (auto* transform = ecs.tryGetComponent<engine::ecs::Transform>(entity)) {
                        transform->setPosition(piece.position);
                    }
                    break;
                case RecipeKind::Item: break; // plans don't lay out items
            }
            if (ecs.isEntityAlive(entity)) (void)world.getChunks().addMember(ecs, entity, coord);
        }

        engine::ecs::Entity ChunkContent::make(const engine::spatial::EntityRecipe& recipe, const engine::spatial::ChunkCoord coord, const std::size_t index) {
            auto& ecs = world.getECS();
            // whatever making it rolls (and its on_spawn) draws from a stream of its own, so
            // loading a chunk doesn't change the run's other rolls
            const engine::core::ScopedRandomStream stream(engine::core::random(),
                                                     world.getChunks().seedOf(coord) + 0x9e3779b97f4a7c15ULL * (index + 1));
            engine::ecs::Entity entity = engine::ecs::NullEntity;
            const auto kind = recipeKindOf(recipe.kind);
            if (!kind) return engine::ecs::NullEntity; // a kind this build doesn't know
            switch (*kind) {
                case RecipeKind::Enemy: entity = spawnEnemy(world, recipe.id, recipe.position); break;
                case RecipeKind::Scrap:
                    // lying until collected, or (a saved run's) what it had left
                    entity = spawnScrap(world, recipe.data.is_number() ? recipe.data.to_number<int>() : 0, recipe.position,
                                        recipe.life);
                    break;
                case RecipeKind::Body:
                    entity = spawnBody(world, recipe.id, recipe.position,
                                       {.scale = recipe.scale, .rotation = recipe.rotation,
                                        .velocity = recipe.velocity, .spin = recipe.spin, .seed = recipe.seed});
                    break;
                case RecipeKind::Item:
                    if (makeItem) entity = makeItem(recipe);
                    break;
            }
            if (!ecs.isEntityAlive(entity)) return engine::ecs::NullEntity;
            if (auto* transform = ecs.tryGetComponent<engine::ecs::Transform>(entity)) {
                transform->setPosition(recipe.position);
                transform->setRotation(sf::degrees(recipe.rotation));
            }
            if (auto* body = ecs.tryGetComponent<engine::physics::Rigidbody>(entity)) {
                body->velocity = recipe.velocity;
                body->spin = recipe.spin;
            }
            if ((*kind == RecipeKind::Enemy || *kind == RecipeKind::Body) && recipe.data.is_number()) {
                if (auto* health = ecs.tryGetComponent<combat::Health>(entity)) {
                    health->current = std::clamp(recipe.data.to_number<float>(), 0.f, health->max);
                }
            }
            return entity;
        }

        engine::scripting::LuaFunctionRef* ChunkContent::functionOf(const content::ChunkGeneratorDefinition& generator) {
            auto found = functions.find(generator.id);
            if (found == functions.end()) {
                try {
                    found = functions.emplace(generator.id, scripts.function(generator.script, generator.generate)).first;
                } catch (const std::exception& error) {
                    engine::log::writeOnce<engine::log::Level::Error>("chunk generator load " + generator.id,
                                                              "Chunk generator '{}': {}", generator.id, error.what());
                    return nullptr;
                }
            }
            return &found->second;
        }

        engine::scripting::LuaFunctionRef* ChunkContent::planOf(const content::StructureDefinition& structure) {
            auto found = plans.find(structure.id);
            if (found == plans.end()) {
                try {
                    found = plans.emplace(structure.id, scripts.function(structure.script, structure.plan)).first;
                } catch (const std::exception& error) {
                    engine::log::writeOnce<engine::log::Level::Error>("structure plan load " + structure.id,
                                                              "Structure '{}': {}", structure.id, error.what());
                    return nullptr;
                }
            }
            return &found->second;
        }

        void ChunkContent::generate(const engine::spatial::ChunkCoord coord, engine::spatial::Chunk& chunk) {
            auto& chunks = world.getChunks();
            engine::core::Random random(chunks.seedOf(coord));
            // a chunk a structure covers holds its pieces, and nothing a generator would add
            if (const auto* structure = world.getSectors().structureAt(coord)) {
                chunk.generator = structure->id;
                const engine::core::ScopedRandomStream stream(engine::core::random(), anySeed(random));
                const auto& grid = chunks.getGrid();
                for (const auto& piece : structure->pieces) {
                    if (grid.coordOf(piece.position) == coord) spawnPiece(piece, coord);
                }
                return;
            }
            const int distance = chunks.distanceFromOrigin(coord);
            const auto* generator = pickByWeight(generators, distance, random);
            if (!generator) return;
            chunk.generator = generator->id;
            if (generator->generate.empty()) return;
            auto* function = functionOf(*generator);
            if (!function) return;

            // math.random and everything the spawned things roll draw from the chunk's own stream
            const engine::core::ScopedRandomStream stream(engine::core::random(), anySeed(random));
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

    engine::spatial::ChunkHooks chunkHooks(engine::World& world, engine::scripting::ScriptManager& scripts,
                                           const std::vector<content::ChunkGeneratorDefinition>& generators,
                                           const std::vector<content::StructureDefinition>& structures,
                                           std::function<engine::ecs::Entity(const engine::spatial::EntityRecipe&)> makeItem) {
        auto content = std::make_shared<ChunkContent>(world, scripts, generators, structures, std::move(makeItem));
        return {
            .planSector = [content](const engine::spatial::SectorCoord coord, engine::spatial::Sector& sector) {
                content->planSector(coord, sector);
            },
            .generate = [content](const engine::spatial::ChunkCoord coord, engine::spatial::Chunk& chunk) {
                content->generate(coord, chunk);
            },
            .describe = &describeForUnload,
            .make = [content](const engine::spatial::EntityRecipe& recipe, const engine::spatial::ChunkCoord coord,
                              const std::size_t index) { return content->make(recipe, coord, index); },
        };
    }
}
