// lua_world_bind: see lua_world_bindings.h
#include "game/World/lua_world_bindings.h"
#include "engine/Scripting/sol_optional_compat.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>
#include <tuple>

#include <sol/sol.hpp>

#include "engine/Spatial/ChunkMember.h"
#include "engine/ECS/Placement.h"
#include "game/Inventory/Pickup.h"
#include "engine/ECS/World.h"
#include "game/Game.h"
#include "game/World/BodyRegistry.h"
#include "game/World/Bodies.h"
#include "game/World/Spawners.h"
#include "engine/Scripting/LuaBind.h"
#include "engine/Scripting/LuaHook.h"
#include "engine/Physics/OpenCLCollisionDetector.h"
#include "game/Inventory/Pickups.h"
#include "game/World/ChunkContent.h"
#include "game/Combat/Queries.h"
#include "game/Combat/Targeting.h"
#include "game/Ship/Drone.h"
#include "engine/Core/Math.h"
#include "engine/Core/Math.h"
#include "engine/Core/Random.h"

namespace ms::world {
    namespace {
        // what world.chunks hands Lua: the chunk map, with the world's ecs at hand
        struct ChunksView {
            engine::World* world;
        };

        // spawn_body's options: { scale, rotation, velocity, spin, seed }, all optional;
        // `what` names the call in errors
        engine::ecs::Placement placementOf(const sol::optional<sol::table>& options, const char* what) {
            const auto placement = engine::scripting::read_options<engine::ecs::Placement>(options, what);
            if (placement.scale <= 0.f) throw std::runtime_error(std::string(what) + ": 'scale' must be above 0");
            return placement;
        }

        // world:spawn_pickup's options
        struct PickupOptions {
            float life = inventory::Pickup{}.lifeLeft;
            bool magnetic = false;
            float scale = inventory::PickupLook{}.scale;
            float glow = inventory::PickupLook{}.glow;
            bool interact = false;
            std::string label;
        };

        // world:spawn_loot's options
        struct LootOptions {
            std::optional<int> tier; // none: by how far out the position is
            float life = inventory::Pickup{}.lifeLeft;
        };
    }

    void lua_world_bind(sol::state& lua, Game& game) {
        using engine::scripting::maybe;
        using engine::scripting::values_or_nil;
        using engine::spatial::SpatialIndex;
        // world.spatial: the chunks around the camera and their quadtrees (see CUSTOM_ENTITIES.md)
        lua.new_usertype<SpatialIndex>("SpatialIndex", sol::no_constructor,
            "chunk_size", sol::property([](const SpatialIndex& index) { return index.grid().size(); }),
            "active_bounds", sol::property(&SpatialIndex::activeBounds),
            "active_chunk_count", sol::property(&SpatialIndex::activeCount),
            // index:chunk_of(position) -> x, y
            "chunk_of", [](const SpatialIndex& index, const sf::Vector2f& position) {
                const auto chunk = index.grid().coordOf(position);
                return std::make_tuple(chunk.x, chunk.y);
            },
            "chunk_bounds", [](const SpatialIndex& index, const int x, const int y) {
                return index.grid().boundsOf(engine::spatial::ChunkCoord{x, y});
            },
            "is_active", [](const SpatialIndex& index, const sf::Vector2f& position) {
                return index.isActive(index.grid().coordOf(position));
            },
            "insert", [](SpatialIndex& index, engine::ecs::Entity entity, const sf::FloatRect& bounds) { index.insert(entity, bounds); },
            "remove", [](SpatialIndex& index, engine::ecs::Entity entity) { index.remove(entity); },
            "update", [](SpatialIndex& index, engine::ecs::Entity entity, const sf::FloatRect& bounds) { index.update(entity, bounds); },
            "query", [](const SpatialIndex& index, const sf::FloatRect& bounds) { return sol::as_table(index.query(bounds)); },
            "query_radius", [](const SpatialIndex& index, float radius, const sf::Vector2f& point) {
                return sol::as_table(index.query(radius, point));
            },
            "query_all", [](const SpatialIndex& index) { return sol::as_table(index.queryAll()); },
            "clear", &SpatialIndex::clear);

        // world.chunks: which chunks are loaded and what they own (see CUSTOM_ENTITIES.md, Chunks)
        const auto chunksOf = [](const ChunksView& view) -> engine::spatial::ChunkMap& { return view.world->getChunks(); };
        const auto coordAt = [chunksOf](const ChunksView& view, const sf::Vector2f& position) {
            return chunksOf(view).getGrid().coordOf(position);
        };
        lua.new_usertype<ChunksView>("Chunks", sol::no_constructor,
            "chunk_size", sol::readonly_property([chunksOf](const ChunksView& view) { return chunksOf(view).getGrid().size(); }),
            "active_count", sol::readonly_property([chunksOf](const ChunksView& view) {
                return chunksOf(view).count(engine::spatial::ChunkState::Active);
            }),
            "loaded_count", sol::readonly_property([chunksOf](const ChunksView& view) {
                return chunksOf(view).count(engine::spatial::ChunkState::Loaded);
            }),
            "queued_count", sol::readonly_property([chunksOf](const ChunksView& view) {
                return chunksOf(view).count(engine::spatial::ChunkState::Queued);
            }),
            // unloaded chunks kept in the store, and what they hold: entities stored whole,
            // and enemies, scrap and bodies stored as recipes to make them again
            "stored_chunk_count", sol::readonly_property([chunksOf](const ChunksView& view) {
                return chunksOf(view).store().chunkCount();
            }),
            "stored_whole_count", sol::readonly_property([chunksOf](const ChunksView& view) {
                return chunksOf(view).store().wholeEntityCount();
            }),
            "stored_recipe_count", sol::readonly_property([chunksOf](const ChunksView& view) {
                return chunksOf(view).store().recipeCount();
            }),
            // chunks:state_at(position) -> "active", "loaded", "queued", or nil when unloaded
            "state_at", [chunksOf, coordAt](const ChunksView& view, const sf::Vector2f& position) -> std::optional<std::string> {
                const auto state = chunksOf(view).stateOf(coordAt(view, position));
                if (!state) return std::nullopt;
                return std::string(engine::spatial::nameOf(*state));
            },
            // chunks:generator_at(position) -> the id of the generator that filled it, or nil
            "generator_at", [chunksOf, coordAt](const ChunksView& view, const sf::Vector2f& position) -> std::optional<std::string> {
                const auto* chunk = chunksOf(view).find(coordAt(view, position));
                if (!chunk || chunk->generator.empty()) return std::nullopt;
                return chunk->generator;
            },
            // chunks:distance_at(position) -> how many chunks out it is from where the run started
            "distance_at", [chunksOf, coordAt](const ChunksView& view, const sf::Vector2f& position) {
                return chunksOf(view).distanceFromOrigin(coordAt(view, position));
            },
            // chunks:home_of(entity) -> x, y of the chunk it is a member of, or nil
            "home_of", [](const ChunksView& view, const engine::ecs::Entity entity, sol::this_state state) {
                const auto* member = view.world->getECS().tryGetComponent<engine::spatial::ChunkMember>(entity);
                return values_or_nil(state, member ? std::optional(std::tuple(member->home.x, member->home.y)) : std::nullopt);
            },
            // chunks:add_group(x, y, width, height) -> whether those chunks are now a group
            // that loads, wakes, freezes and unloads as one (false: too big, or overlapping
            // another group)
            "add_group", [chunksOf](const ChunksView& view, const int x, const int y, const int width, const int height) {
                return chunksOf(view).addGroup({{x, y}, {x + width - 1, y + height - 1}});
            },
            // chunks:group_at(position) -> x, y, width, height of the group that chunk is in, or nil
            "group_at", [chunksOf, coordAt](const ChunksView& view, const sf::Vector2f& position, sol::this_state state) {
                const auto group = chunksOf(view).groupOf(coordAt(view, position));
                return values_or_nil(state, group ? std::optional(std::tuple(group->min.x, group->min.y, group->width(), group->height()))
                                                  : std::nullopt);
            },
            "group_count", sol::readonly_property([chunksOf](const ChunksView& view) { return chunksOf(view).groupCount(); }),
            // chunks:add_member(entity) -> whether the chunk it is in took it as a member (to
            // be stored with it); false when that chunk isn't filled or it is a member already
            "add_member", [chunksOf](const ChunksView& view, const engine::ecs::Entity entity) {
                return chunksOf(view).addMember(view.world->getECS(), entity);
            },
            // chunks:structure_at(position) -> the id of the structure covering that chunk, or nil
            "structure_at", [coordAt](const ChunksView& view, const sf::Vector2f& position) -> std::optional<std::string> {
                const auto* structure = view.world->getSectors().structureAt(coordAt(view, position));
                return structure ? std::optional(structure->id) : std::nullopt;
            },
            "sector_count", sol::readonly_property([](const ChunksView& view) { return view.world->getSectors().sectorCount(); }),
            "structure_count", sol::readonly_property([](const ChunksView& view) {
                return view.world->getSectors().structureCount();
            }),
            // chunks:is_dormant(entity): frozen in a loaded chunk that isn't active
            "is_dormant", [](const ChunksView& view, const engine::ecs::Entity entity) {
                return view.world->getECS().hasComponent<engine::spatial::Dormant>(entity);
            });

        // what a chunk generator's function gets (see CUSTOM_ENTITIES.md, Chunk generators):
        // bounds, generator, distance and world, plus what is added below
        const auto addMember = [](const ChunkContext& chunk, const engine::ecs::Entity entity) -> std::optional<engine::ecs::Entity> {
            if (entity == engine::ecs::NullEntity) return std::nullopt;
            return maybe(chunk.addMember(entity));
        };
        engine::scripting::bind_view<ChunkContext>(lua, "ChunkContext")
            .property("x", [](const ChunkContext& chunk) { return chunk.coord.x; })
            .property("y", [](const ChunkContext& chunk) { return chunk.coord.y; })
            .property("center", [](const ChunkContext& chunk) { return chunk.bounds.getCenter(); })
            .property("size", [](const ChunkContext& chunk) { return chunk.bounds.size.x; })
            // chunk:random_point([margin]) -> a point in the chunk at least margin px from its edges
            .method("random_point", [](const ChunkContext& chunk, const sol::optional<float> margin) {
                chunk.checkOpen("random_point");
                const auto& bounds = chunk.bounds;
                const float inset = std::clamp(margin.value_or(0.f), 0.f, bounds.size.x / 2.f - 1.f);
                auto& random = engine::core::random();
                return sf::Vector2f{random.uniform(bounds.position.x + inset, bounds.position.x + bounds.size.x - inset),
                                    random.uniform(bounds.position.y + inset, bounds.position.y + bounds.size.y - inset)};
            })
            // chunk:add_member(entity) -> the entity, now a member of the chunk
            .method("add_member", addMember)
            // chunk:spawn_enemy(id, position) -> the chunk's new enemy, or nil (unknown id)
            .method("spawn_enemy", [addMember](const ChunkContext& chunk, const std::string& id, const sf::Vector2f& position) {
                chunk.checkOpen("spawn_enemy");
                return addMember(chunk, spawnEnemy(*chunk.world, id, position));
            })
            // chunk:spawn_scrap(value, position) -> scrap that stays until collected
            .method("spawn_scrap", [addMember](const ChunkContext& chunk, const int value, const sf::Vector2f& position) {
                chunk.checkOpen("spawn_scrap");
                if (value <= 0) throw std::runtime_error("chunk:spawn_scrap: the value must be above 0");
                return addMember(chunk, spawnScrap(*chunk.world, value, position, inventory::Pickup::Forever));
            })
            // chunk:spawn_loot(table, position) -> what the loot table gave (a list), lying
            // until collected, rolled at the tier of the chunk's distance from the start
            .method("spawn_loot", [addMember](const ChunkContext& chunk, const std::string& table, const sf::Vector2f& position) {
                chunk.checkOpen("spawn_loot");
                std::vector<engine::ecs::Entity> kept;
                for (const auto entity : spawnLoot(*chunk.world, table, position, std::nullopt, inventory::Pickup::Forever)) {
                    if (const auto made = addMember(chunk, entity)) kept.push_back(*made);
                }
                return sol::as_table(kept);
            })
            // chunk:spawn_body(kind, position [, options]) -> the chunk's new body, or nil (unknown kind)
            .method("spawn_body", [addMember](const ChunkContext& chunk, const std::string& kind, const sf::Vector2f& position,
                                              const sol::optional<sol::table> options) {
                chunk.checkOpen("spawn_body");
                return addMember(chunk, spawnBody(*chunk.world, kind, position, placementOf(options, "chunk:spawn_body")));
            });

        // what a structure's plan function gets (see CUSTOM_ENTITIES.md, Structures): reach,
        // plus what is added below
        engine::scripting::bind_view<StructurePlan>(lua, "StructurePlan")
            .property("id", [](const StructurePlan& plan) { return plan.structure->id; })
            .property("center", [](const StructurePlan& plan) { return plan.structure->center; })
            .property("distance", [](const StructurePlan& plan) { return plan.structure->distance; })
            .property("piece_count", [](const StructurePlan& plan) { return plan.structure->pieces.size(); })
            // plan:body(kind, position [, { scale, rotation, velocity, spin }]) -> the kind's
            // table (bodies.kinds[kind]), for what the plan lays out around it
            .method("body", [](const StructurePlan& plan, const std::string& kind, const sf::Vector2f& position,
                               const sol::optional<sol::table> options, sol::this_state state) {
                plan.checkOpen("body");
                const auto found = world::bodyKind(sol::state_view(state.lua_state()), kind);
                if (!found) throw std::runtime_error("plan:body: no body kind '" + kind + "' (bodies.define makes one)");
                auto placement = placementOf(options, "plan:body");
                // what its make draws from, from the sector's stream like everything else here
                placement.seed = engine::core::random().integer<std::uint64_t>(1, std::numeric_limits<std::uint64_t>::max());
                plan.add({.recipe = bodyRecipe(kind, position, placement),
                          .radius = found->get_or("radius", world::DefaultBodyRadius) * placement.scale});
                return *found;
            })
            // plan:enemy(id, position)
            .method("enemy", [](const StructurePlan& plan, const std::string& id, const sf::Vector2f& position) {
                plan.checkOpen("enemy");
                plan.add({.recipe = enemyRecipe(id, position), .radius = 64.f});
            })
            // plan:scrap(value, position)
            .method("scrap", [](const StructurePlan& plan, const int value, const sf::Vector2f& position) {
                plan.checkOpen("scrap");
                if (value <= 0) throw std::runtime_error("plan:scrap: the value must be above 0");
                // lying until collected
                plan.add({.recipe = scrapRecipe({.value = value, .life = inventory::Pickup::Forever}, position), .radius = 16.f});
            });

        // body kinds: bodies.define and bodies.kinds (World/BodyRegistry.h), and what a
        // kind's make(body) and on_death(body) get: world, entity, kind, scale, seed,
        // killer (on_death, nil when unknown), plus ecs and position
        installBodyRegistry(lua);
        engine::scripting::bind_view<BodyContext>(lua, "BodyContext")
            .property("ecs", [](const BodyContext& body) -> engine::ecs::ECS& { return body.world->getECS(); })
            .property("position", [](const BodyContext& body) {
                return combat::positionOf(body.world->getECS(), body.entity).value_or(sf::Vector2f{});
            });

        lua.new_usertype<engine::World>("World", sol::no_constructor,
            "game", sol::readonly_property([&game](engine::World&) -> Game& { return game; }),
            "ecs", sol::property(&engine::World::getECS),
            "spatial", sol::property(sol::resolve<SpatialIndex&()>(&engine::World::getSpatialIndex)),
            "chunks", sol::readonly_property([](engine::World& world) { return ChunksView{&world}; }),
            "main_window", sol::property(&engine::World::getMainWindow),
            "collision_detector", sol::readonly_property([&game](engine::World&) -> engine::physics::OpenCLCollisionDetector& {
                return game.getCollisionDetector();
            }),
            // world:nearest_enemy(position [, on_screen_only = true]) -> the closest enemy, or nil
            "nearest_enemy", [](engine::World& world, const sf::Vector2f& position, const sol::optional<bool> onScreenOnly) {
                return maybe(combat::nearestEnemy(world, position, onScreenOnly.value_or(true)));
            },
            // world:spawn_pickup(sprite, position, on_collect [, {life, magnetic, scale, glow,
            // interact, label}]) -> the pickup. on_collect(context) runs when the ship flies
            // over it (with interact: when E is pressed next to it, under a "Press E to pick
            // up <label>" prompt); return false to leave it lying there (nothing, or true, takes it)
            "spawn_pickup", [](engine::World& world, const std::string& sprite, const sf::Vector2f& position,
                               sol::protected_function onCollect, const sol::optional<sol::table> options) {
                const auto chosen = engine::scripting::read_options<PickupOptions>(options, "spawn_pickup");
                inventory::Pickup pickup;
                pickup.lifeLeft = chosen.life;
                pickup.magnetic = chosen.magnetic;
                pickup.interact = chosen.interact;
                pickup.label = chosen.label;
                // one that fails leaves it lying there too
                pickup.onCollect = engine::scripting::luaHook(std::move(onCollect), "spawn_pickup on_collect",
                                                              &engine::scripting::LuaAnswer::accepted);
                return inventory::spawnPickup(world, position, sprite, std::move(pickup), {.scale = chosen.scale, .glow = chosen.glow});
            },
            // world:spawn_enemy(id, position) -> the new enemy, or nil (unknown id, or it failed)
            "spawn_enemy", [](engine::World& world, const std::string& id, const sf::Vector2f& position) {
                return maybe(spawnEnemy(world, id, position));
            },
            // world:spawn_body(kind, position [, { scale, rotation, velocity, spin, seed }])
            // -> the body, or nil for an unknown kind (or when its make failed)
            "spawn_body", [](engine::World& world, const std::string& kind, const sf::Vector2f& position,
                             const sol::optional<sol::table> options) {
                return maybe(spawnBody(world, kind, position, placementOf(options, "spawn_body")));
            },
            // world:spawn_scrap(value, position [, life]) -> scrap for the shop, gone after
            // life seconds (math.huge keeps it until it is collected)
            "spawn_scrap", [](engine::World& world, const int value, const sf::Vector2f& position, const sol::optional<float> life) {
                if (value <= 0) throw std::runtime_error("spawn_scrap: the value must be above 0");
                return maybe(spawnScrap(world, value, position, life.value_or(inventory::Pickup{}.lifeLeft)));
            },
            // world:spawn_loot(table, position [, { tier, life }]) -> what the loot table gave
            // (a list): by default rolled at the tier of how far out `position` is, gone after
            // `life` seconds (15; math.huge keeps it until it is collected)
            "spawn_loot", [](engine::World& world, const std::string& table, const sf::Vector2f& position,
                             const sol::optional<sol::table> options) {
                const auto chosen = engine::scripting::read_options<LootOptions>(options, "spawn_loot");
                return sol::as_table(spawnLoot(world, table, position, chosen.tier, chosen.life));
            },
            // world:cast(spell, owner, from, towards) -> the shot that spell makes by itself, or
            // nil: owner's, from that point towards the other. enemy_only spells too
            "cast", [](engine::World& world, const std::string& spell, const engine::ecs::Entity owner, const sf::Vector2f& from,
                       const sf::Vector2f& towards) {
                return maybe(castSpellById(world, spell, owner, from, engine::core::angleFromDirection(towards - from).asRadians()));
            },
            // world:keep_drone(owner, name, sprite) -> the owner's drone of that name, made when it
            // has none; it leaves half a second after it was last asked for (Ship/Drone.h)
            "keep_drone", [](engine::World& world, const engine::ecs::Entity owner, const std::string& name, const std::string& sprite) {
                return maybe(ship::keepDrone(world, owner, name, sprite));
            },
            // world:is_on_screen(position [, margin]): inside the camera's view, grown by
            // margin px on every side (negative shrinks it)
            "is_on_screen", [](engine::World& world, const sf::Vector2f& position, const sol::optional<float> margin) {
                auto area = engine::core::visibleArea(world.getCamera());
                const float grow = margin.value_or(0.f);
                area.position -= {grow, grow};
                area.size += {2.f * grow, 2.f * grow};
                return area.contains(position);
            },
            "update", &engine::World::update);
    }
}
