#ifndef METEORSHIP_CHUNKSYSTEM_H
#define METEORSHIP_CHUNKSYSTEM_H

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include <SFML/Graphics/Rect.hpp>

#include "Content/Definitions.h"
#include "ECS/Entity.h"
#include "ECS/System.h"
#include "Scripting/LuaScripts.h"
#include "Systems/Spatial/ChunkMap.h"
#include "Utility/Random.h"

namespace ms {
    class World;
}

namespace ms::scripting {
    class ScriptManager;
}

namespace ms::systems {
    // What a chunk generator's Lua function gets (Lua: ChunkContext, see
    // CUSTOM_ENTITIES.md). It only works during that call: spawning or adopting through
    // it later raises a Lua error.
    struct ChunkContext {
        World* world = nullptr;
        ChunkCoord coord;
        sf::FloatRect bounds;
        std::string generator;
        int distance = 0; // chunks from where the run started
        bool open = true;

        // the entity goes into the chunk's keeping (ChunkMap::adopt). Throws once the
        // call is over.
        ecs::Entity adopt(ecs::Entity entity) const;
        // throws std::runtime_error when the generation call is over
        void checkOpen(const char* what) const;
    };

    // Runs the chunks' lives every step (ChunkMap::update, around the camera) and fills
    // each chunk the first time it loads: from the chunk's own seed it picks one of the
    // generators that fit its distance from the start, by weight, and calls that
    // generator's Lua function in the chunk's own random stream. The same run seed
    // therefore makes the same chunks, whatever order the player visits them in. After
    // that the chunk is saved and restored by ChunkMap, never generated again: enemies and
    // lying scrap as recipes (describe / make), everything else whole.
    class ChunkSystem : public ecs::System {
        scripting::ScriptManager& scripts;
        const std::vector<content::ChunkGeneratorDefinition>& generators;
        std::unordered_map<std::string, scripting::LuaFunctionRef> functions; // by generator id
        ChunkMap::Generate generateHook;
        bool recipesSet = false;

        void generate(ChunkCoord coord, Chunk& chunk);
        // an enemy or lying scrap made again from its recipe, in a random stream of its own
        ecs::Entity make(const EntityRecipe& recipe, ChunkCoord coord, std::size_t index);
        scripting::LuaFunctionRef* functionOf(const content::ChunkGeneratorDefinition& generator);

    public:
        // how long the last step's generation took, for the F1 overlay
        float lastUpdateSeconds = 0.f;

        ChunkSystem(scripting::ScriptManager& scripts, const std::vector<content::ChunkGeneratorDefinition>& generators);

        void update(float) override;

        // The recipe for an enemy (from its definition, with where it was, how it moved and
        // the health it had left) or for scrap lying until collected; nullopt for anything
        // else, which is kept whole. What a recipe leaves out (Lua state, a tree halfway
        // through, status effects) starts over when the enemy is made again, as it would
        // for a new one, and its on_spawn runs again.
        [[nodiscard]] static std::optional<EntityRecipe> describe(ecs::ECS& ecs, ecs::Entity entity);

        // The generator a chunk this far from the start gets, drawn from `random`
        // (nullptr when none fits).
        static const content::ChunkGeneratorDefinition* pick(
            const std::span<const content::ChunkGeneratorDefinition> generators, const int distance,
            utility::Random& random) {
            float total = 0.f;
            for (const auto& generator : generators) {
                if (generator.fits(distance)) total += generator.weight;
            }
            if (total <= 0.f) return nullptr;
            float roll = random.uniform(0.f, total);
            const content::ChunkGeneratorDefinition* last = nullptr;
            for (const auto& generator : generators) {
                if (!generator.fits(distance)) continue;
                if (roll < generator.weight) return &generator;
                roll -= generator.weight;
                last = &generator;
            }
            return last; // only reached through rounding
        }
    };
}

#endif //METEORSHIP_CHUNKSYSTEM_H
