#ifndef METEORSHIP_CHUNKSYSTEM_H
#define METEORSHIP_CHUNKSYSTEM_H

#include <cstddef>
#include <optional>
#include <ranges>
#include <string>
#include <unordered_map>
#include <vector>

#include <SFML/Graphics/Rect.hpp>

#include "game/Content/Definitions.h"
#include "engine/ECS/Entity.h"
#include "engine/ECS/System.h"
#include "engine/Scripting/LuaScripts.h"
#include "engine/Systems/Spatial/ChunkMap.h"
#include "engine/Systems/Spatial/SectorMap.h"
#include "engine/Utility/Random.h"

namespace ms::engine {
    class World;
}
namespace ms::engine::scripting {
    class ScriptManager;
}
namespace ms::systems {
    // What a chunk generator's Lua function gets (Lua: ChunkContext, see
    // CUSTOM_ENTITIES.md). It only works during that call: spawning or adopting through
    // it later raises a Lua error.
    struct ChunkContext {
        engine::World* world = nullptr;
        engine::systems::ChunkCoord coord;
        sf::FloatRect bounds;
        std::string generator;
        int distance = 0; // chunks from where the run started
        bool open = true;

        // the entity goes into the chunk's keeping (ChunkMap::adopt). Throws once the
        // call is over.
        engine::ecs::Entity adopt(engine::ecs::Entity entity) const;
        // throws std::runtime_error when the generation call is over
        void checkOpen(const char* what) const;
    };

    // What a structure's plan function gets (Lua: StructurePlan, see CUSTOM_ENTITIES.md):
    // the structure being laid out, to add pieces to. Like ChunkContext, only during the call.
    struct StructurePlan {
        engine::systems::Structure* structure = nullptr;
        const std::vector<content::ObstacleDefinition>* obstacles = nullptr;
        float reach = 0.f; // px around the centre that pieces surely fit in
        bool open = true;

        // throws std::runtime_error when the plan call is over
        void checkOpen(const char* what) const;
        // how far an obstacle of that definition and scale reaches; throws for an unknown id
        [[nodiscard]] float obstacleRadius(const std::string& id, float scale) const;
        void add(engine::systems::StructurePiece piece) const;
    };

    // Runs the chunks' lives every step (ChunkMap::update, around the camera).
    //
    // First it plans every sector the unload ring reaches that isn't planned yet
    // (SectorMap): from the sector's own seed it puts a structure's centre somewhere in
    // the sector, picks one of the structures that fit that centre's distance from the
    // start, by weight, and calls its Lua plan function in the sector's own random
    // stream. A structure covering more than one chunk makes those chunks a group, so it
    // loads and wakes as one.
    //
    // Then it fills each chunk the first time it loads. A chunk a structure covers gets
    // that structure's pieces that lie in it. Any other picks one of the generators that
    // fit its distance from the start, by weight, from its own seed, and that generator's
    // Lua function runs in the chunk's own random stream. The same run seed therefore
    // makes the same world, whatever order the player visits it in. After that the chunk
    // is saved and restored by ChunkMap, never generated again: enemies, obstacles and
    // lying scrap as recipes (describe / make), everything else whole.
    class ChunkSystem : public engine::ecs::System {
        engine::scripting::ScriptManager& scripts;
        const std::vector<content::ChunkGeneratorDefinition>& generators;
        const std::vector<content::StructureDefinition>& structures;
        const std::vector<content::ObstacleDefinition>& obstacles;
        std::unordered_map<std::string, engine::scripting::LuaFunctionRef> functions; // by generator id
        std::unordered_map<std::string, engine::scripting::LuaFunctionRef> plans;     // by structure id
        engine::systems::ChunkMap::Generate generateHook;
        engine::systems::SectorMap::Plan planHook;
        bool recipesSet = false;

        void planSector(engine::systems::SectorCoord coord, engine::systems::Sector& sector);
        void generate(engine::systems::ChunkCoord coord, engine::systems::Chunk& chunk);
        // one of a structure's pieces, in the keeping of the chunk being generated
        void spawnPiece(const engine::systems::StructurePiece& piece);
        // an enemy or lying scrap made again from its recipe, in a random stream of its own
        engine::ecs::Entity make(const engine::systems::EntityRecipe& recipe, engine::systems::ChunkCoord coord, std::size_t index);
        engine::scripting::LuaFunctionRef* functionOf(const content::ChunkGeneratorDefinition& generator);
        engine::scripting::LuaFunctionRef* planOf(const content::StructureDefinition& structure);

    public:
        // how long the last step's generation took, for the F1 overlay
        float lastUpdateSeconds = 0.f;

        ChunkSystem(engine::scripting::ScriptManager& scripts, const std::vector<content::ChunkGeneratorDefinition>& generators,
                    const std::vector<content::StructureDefinition>& structures,
                    const std::vector<content::ObstacleDefinition>& obstacles);

        void update(float) override;

        // The recipe for an enemy or an obstacle (from its definition, with where it was,
        // how it moved and the health it had left; an obstacle also its size and outline)
        // or for scrap lying until collected; nullopt for anything else, which is kept whole. What a recipe leaves out (Lua state, a tree halfway
        // through, status effects) starts over when the enemy is made again, as it would
        // for a new one, and its on_spawn runs again.
        [[nodiscard]] static std::optional<engine::systems::EntityRecipe> describe(engine::ecs::ECS& ecs, engine::ecs::Entity entity);

        // The generator (or structure) something this far from the start gets, drawn from
        // `random` by weight among those that fit (nullptr when none fits).
        template<std::ranges::forward_range Definitions>
        static const std::ranges::range_value_t<Definitions>* pick(const Definitions& generators, const int distance,
                                                                   engine::utility::Random& random) {
            float total = 0.f;
            for (const auto& generator : generators) {
                if (generator.fits(distance)) total += generator.weight;
            }
            if (total <= 0.f) return nullptr;
            float roll = random.uniform(0.f, total);
            const std::ranges::range_value_t<Definitions>* last = nullptr;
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
