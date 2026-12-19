#include "game/World/ChunkContent.h"

#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "game/Combat/Health.h"
#include "game/Inventory/Pickup.h"
#include "engine/ECS/Transform.h"
#include "engine/ECS/World.h"
#include "engine/Scripting/LuaScripts.h"
#include "engine/Scripting/ScriptManager.h"
#include "engine/Spatial/ChunkMap.h"
#include "engine/Spatial/SectorMap.h"
#include "engine/Core/Log.h"
#include "engine/Saves/SavedEntity.h"

namespace ms::world {
    void ChunkContext::checkOpen(const char* what) const {
        if (!open) {
            throw std::runtime_error(std::string("chunk:") + what +
                                     ": the chunk's generation is over (use it only inside the generate function)");
        }
    }

    engine::ecs::Entity ChunkContext::addMember(const engine::ecs::Entity entity) const {
        checkOpen("add_member"); // its Lua name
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

    bool isLeaving(engine::ecs::ECS& ecs, const engine::ecs::Entity entity) {
        if (const auto* health = ecs.tryGetComponent<combat::Health>(entity); health && health->dead) return true;
        const auto* pickup = ecs.tryGetComponent<inventory::Pickup>(entity);
        return pickup && pickup->taken;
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
            const engine::spatial::EntityMakers& makers;
            const std::vector<content::ChunkGeneratorDefinition>& generators;
            const std::vector<content::StructureDefinition>& structures;
            std::unordered_map<std::string, engine::scripting::LuaFunctionRef> functions; // by generator id
            std::unordered_map<std::string, engine::scripting::LuaFunctionRef> plans;     // by structure id

            // A new entity made from the recipe, exactly where it says (its maker may scatter
            // things a little, as scrap's does); NullEntity when nothing makes that kind or its
            // maker can't (an enemy definition that is gone). Both a structure's pieces and
            // what stored chunks saved come from here.
            engine::ecs::Entity place(const engine::spatial::EntityRecipe& recipe);
            engine::scripting::LuaFunctionRef* functionOf(const content::ChunkGeneratorDefinition& generator);
            engine::scripting::LuaFunctionRef* planOf(const content::StructureDefinition& structure);

        public:
            ChunkContent(engine::World& world, engine::scripting::ScriptManager& scripts,
                         const engine::spatial::EntityMakers& makers,
                         const std::vector<content::ChunkGeneratorDefinition>& generators,
                         const std::vector<content::StructureDefinition>& structures)
                : world(world), scripts(scripts), makers(makers), generators(generators), structures(structures) {}

            // ChunkHooks::planSector, generate and make (see chunkHooks)
            void planSector(engine::spatial::SectorCoord coord, engine::spatial::Sector& sector);
            void generate(engine::spatial::ChunkCoord coord, engine::spatial::Chunk& chunk);
            // a saved entity made again from its recipe where it was, in a random stream of
            // its own, with its saved components put back on it
            engine::ecs::Entity make(const engine::saves::SavedEntity& saved, engine::spatial::ChunkCoord coord, std::size_t index);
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

        engine::ecs::Entity ChunkContent::place(const engine::spatial::EntityRecipe& recipe) {
            const auto entity = makers.make(recipe);
            auto& ecs = world.getECS();
            if (!ecs.isEntityAlive(entity)) return engine::ecs::NullEntity;
            if (auto* transform = ecs.tryGetComponent<engine::ecs::Transform>(entity)) {
                transform->setPosition(recipe.position);
            }
            return entity;
        }

        engine::ecs::Entity ChunkContent::make(const engine::saves::SavedEntity& saved, const engine::spatial::ChunkCoord coord,
                                               const std::size_t index) {
            // whatever making it rolls (and its on_spawn) draws from a stream of its own, so
            // loading a chunk doesn't change the run's other rolls
            const engine::core::ScopedRandomStream stream(engine::core::random(),
                                                          world.getChunks().seedOf(coord) + 0x9e3779b97f4a7c15ULL * (index + 1));
            // made where it was; the saved components then put back exactly how it was
            const auto entity = place(makers.recipeOf(saved));
            if (entity != engine::ecs::NullEntity) engine::saves::loadComponents(world.getECS(), entity, saved.components);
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
                    if (grid.coordOf(piece.recipe.position) != coord) continue;
                    if (const auto entity = place(piece.recipe); entity != engine::ecs::NullEntity) {
                        (void)chunks.addMember(world.getECS(), entity, coord);
                    }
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
                                           const engine::spatial::EntityMakers& makers,
                                           const std::vector<content::ChunkGeneratorDefinition>& generators,
                                           const std::vector<content::StructureDefinition>& structures) {
        auto content = std::make_shared<ChunkContent>(world, scripts, makers, generators, structures);
        return {
            .planSector = [content](const engine::spatial::SectorCoord coord, engine::spatial::Sector& sector) {
                content->planSector(coord, sector);
            },
            .generate = [content](const engine::spatial::ChunkCoord coord, engine::spatial::Chunk& chunk) {
                content->generate(coord, chunk);
            },
            .leaving = &isLeaving,
            .make = [content](const engine::saves::SavedEntity& saved, const engine::spatial::ChunkCoord coord,
                              const std::size_t index) { return content->make(saved, coord, index); },
        };
    }
}
