#include "ChunkSystem.h"

#include <cstdint>
#include <limits>
#include <memory>
#include <stdexcept>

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
        const auto view = chunks.getGrid().rangeOf(utility::visibleArea(world.getCamera()));
        lastUpdateSeconds = utility::measureSeconds([&] { chunks.update(world.getECS(), view, generateHook); });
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
