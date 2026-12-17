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
#include "engine/ECS/Transform.h"
#include "game/Inventory/Pickup.h"
#include "engine/ECS/World.h"
#include "game/Game.h"
#include "game/World/BodyRegistry.h"
#include "game/World/Bodies.h"
#include "game/World/Spawners.h"
#include "game/Lua/HookAnswer.h"
#include "engine/Scripting/LuaCall.h"
#include "engine/Physics/OpenCLCollisionDetector.h"
#include "game/Inventory/Pickups.h"
#include "game/World/ChunkContent.h"
#include "game/Combat/Targeting.h"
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
        inline engine::ecs::Placement placementOf(const sol::optional<sol::table>& options, const char* what) {
            engine::ecs::Placement placement;
            if (!options) return placement;
            placement.scale = options->get_or("scale", placement.scale);
            if (placement.scale <= 0.f) throw std::runtime_error(std::string(what) + ": 'scale' must be above 0");
            placement.rotation = options->get_or("rotation", placement.rotation);
            placement.velocity = options->get_or("velocity", placement.velocity);
            placement.spin = options->get_or("spin", placement.spin);
            // as Lua has it: a signed integer, bit for bit (body.seed)
            placement.seed = static_cast<std::uint64_t>(options->get_or<std::int64_t>("seed", 0));
            return placement;
        }
    }

    void lua_world_bind(sol::state& lua, Game& game) {
        // world.spatial: the chunks around the camera and their quadtrees (see CUSTOM_ENTITIES.md)
        lua.new_usertype<engine::spatial::SpatialIndex>("SpatialIndex", sol::no_constructor,
            "chunk_size", sol::property([](const engine::spatial::SpatialIndex& index) { return index.grid().size(); }),
            "active_bounds", sol::property(&engine::spatial::SpatialIndex::activeBounds),
            // the old quadtree's name for the indexed area
            "world_bounds", sol::property(&engine::spatial::SpatialIndex::activeBounds),
            "active_chunk_count", sol::property(&engine::spatial::SpatialIndex::activeCount),
            // index:chunk_of(position) -> x, y
            "chunk_of", [](const engine::spatial::SpatialIndex& index, const sf::Vector2f& position) {
                const auto chunk = index.grid().coordOf(position);
                return std::make_tuple(chunk.x, chunk.y);
            },
            "chunk_bounds", [](const engine::spatial::SpatialIndex& index, const int x, const int y) {
                return index.grid().boundsOf(engine::spatial::ChunkCoord{x, y});
            },
            "is_active", [](const engine::spatial::SpatialIndex& index, const sf::Vector2f& position) {
                return index.isActive(index.grid().coordOf(position));
            },
            "insert", [](engine::spatial::SpatialIndex& index, engine::ecs::Entity entity, const sf::FloatRect& bounds) {
                index.insert(entity, bounds);
            },
            "remove", [](engine::spatial::SpatialIndex& index, engine::ecs::Entity entity) { index.remove(entity); },
            "update", [](engine::spatial::SpatialIndex& index, engine::ecs::Entity entity, const sf::FloatRect& bounds) {
                index.update(entity, bounds);
            },
            "query", [](const engine::spatial::SpatialIndex& index, const sf::FloatRect& bounds) {
                return sol::as_table(index.query(bounds));
            },
            "query_radius", [](const engine::spatial::SpatialIndex& index, float radius, const sf::Vector2f& point) {
                return sol::as_table(index.query(radius, point));
            },
            "query_all", [](const engine::spatial::SpatialIndex& index) { return sol::as_table(index.queryAll()); },
            "clear", &engine::spatial::SpatialIndex::clear);
        // world.chunks: which chunks are loaded and what they own (see CUSTOM_ENTITIES.md, Chunks)
        lua.new_usertype<ChunksView>("Chunks", sol::no_constructor,
            "chunk_size", sol::readonly_property([](const ChunksView& view) { return view.world->getChunks().getGrid().size(); }),
            "active_count", sol::readonly_property([](const ChunksView& view) {
                return view.world->getChunks().count(engine::spatial::ChunkState::Active);
            }),
            "loaded_count", sol::readonly_property([](const ChunksView& view) {
                return view.world->getChunks().count(engine::spatial::ChunkState::Loaded);
            }),
            "queued_count", sol::readonly_property([](const ChunksView& view) {
                return view.world->getChunks().count(engine::spatial::ChunkState::Queued);
            }),
            // unloaded chunks in the store (Lua names them saved), the entities stored whole
            // in them, and the enemies and scrap stored as recipes to make them again
            "saved_count", sol::readonly_property([](const ChunksView& view) { return view.world->getChunks().store().chunkCount(); }),
            "stored_count", sol::readonly_property([](const ChunksView& view) {
                return view.world->getChunks().store().wholeEntityCount();
            }),
            "recipe_count", sol::readonly_property([](const ChunksView& view) { return view.world->getChunks().store().recipeCount(); }),
            // chunks:state_at(position) -> "active", "loaded", "queued", or nil when unloaded
            "state_at", [](const ChunksView& view, const sf::Vector2f& position) -> std::optional<std::string> {
                const auto& chunks = view.world->getChunks();
                const auto state = chunks.stateOf(chunks.getGrid().coordOf(position));
                if (!state) return std::nullopt;
                return std::string(engine::spatial::nameOf(*state));
            },
            // chunks:generator_at(position) -> the id of the generator that filled it, or nil
            "generator_at", [](const ChunksView& view, const sf::Vector2f& position) -> std::optional<std::string> {
                const auto& chunks = view.world->getChunks();
                const auto* chunk = chunks.find(chunks.getGrid().coordOf(position));
                if (!chunk || chunk->generator.empty()) return std::nullopt;
                return chunk->generator;
            },
            // chunks:owner_of(entity) -> x, y of the chunk it is a member of, or nil
            "owner_of", [](const ChunksView& view, const engine::ecs::Entity entity, sol::this_state state) {
                sol::variadic_results results;
                const auto* member = view.world->getECS().tryGetComponent<engine::spatial::ChunkMember>(entity);
                if (!member) {
                    results.push_back(sol::make_object(state, sol::lua_nil));
                } else {
                    results.push_back(sol::make_object(state, member->home.x));
                    results.push_back(sol::make_object(state, member->home.y));
                }
                return results;
            },
            // chunks:add_group(x, y, width, height) -> whether those chunks are now a group
            // that loads, wakes, freezes and unloads as one (false: too big, or overlapping
            // another group)
            "add_group", [](const ChunksView& view, const int x, const int y, const int width, const int height) {
                return view.world->getChunks().addGroup({{x, y}, {x + width - 1, y + height - 1}});
            },
            // chunks:group_at(position) -> x, y, width, height of the group that chunk is in, or nil
            "group_at", [](const ChunksView& view, const sf::Vector2f& position, sol::this_state state) {
                sol::variadic_results results;
                const auto& chunks = view.world->getChunks();
                if (const auto group = chunks.groupOf(chunks.getGrid().coordOf(position))) {
                    for (const int value : {group->min.x, group->min.y, group->width(), group->height()}) {
                        results.push_back(sol::make_object(state, value));
                    }
                } else {
                    results.push_back(sol::make_object(state, sol::lua_nil));
                }
                return results;
            },
            "group_count", sol::readonly_property([](const ChunksView& view) { return view.world->getChunks().groupCount(); }),
            // chunks:keep(entity) -> whether the chunk it is in took it as a member (to be
            // stored with it); false when that chunk isn't filled or it is a member already
            "keep", [](const ChunksView& view, const engine::ecs::Entity entity) {
                return view.world->getChunks().addMember(view.world->getECS(), entity);
            },
            // chunks:structure_at(position) -> the id of the structure covering that chunk, or nil
            "structure_at", [](const ChunksView& view, const sf::Vector2f& position) -> std::optional<std::string> {
                const auto* structure =
                    view.world->getSectors().structureAt(view.world->getChunks().getGrid().coordOf(position));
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

        // what a chunk generator's function gets (see CUSTOM_ENTITIES.md, Chunk generators)
        const auto adopted = [](const ChunkContext& chunk, const engine::ecs::Entity entity) -> std::optional<engine::ecs::Entity> {
            if (entity == engine::ecs::NullEntity) return std::nullopt;
            const auto member = chunk.addMember(entity);
            return member == engine::ecs::NullEntity ? std::nullopt : std::optional(member);
        };
        lua.new_usertype<ChunkContext>("ChunkContext", sol::no_constructor,
            "x", sol::readonly_property([](const ChunkContext& chunk) { return chunk.coord.x; }),
            "y", sol::readonly_property([](const ChunkContext& chunk) { return chunk.coord.y; }),
            "bounds", sol::readonly_property([](const ChunkContext& chunk) { return chunk.bounds; }),
            "center", sol::readonly_property([](const ChunkContext& chunk) { return chunk.bounds.getCenter(); }),
            "size", sol::readonly_property([](const ChunkContext& chunk) { return chunk.bounds.size.x; }),
            "distance", sol::readonly_property([](const ChunkContext& chunk) { return chunk.distance; }),
            "generator", sol::readonly_property([](const ChunkContext& chunk) { return chunk.generator; }),
            "world", sol::readonly_property([](const ChunkContext& chunk) -> engine::World& { return *chunk.world; }),
            // chunk:random_point([margin]) -> a point in the chunk at least margin px from its edges
            "random_point", [](const ChunkContext& chunk, const sol::optional<float> margin) {
                chunk.checkOpen("random_point");
                const auto& bounds = chunk.bounds;
                const float inset = std::clamp(margin.value_or(0.f), 0.f, bounds.size.x / 2.f - 1.f);
                auto& random = engine::core::random();
                return sf::Vector2f{random.uniform(bounds.position.x + inset, bounds.position.x + bounds.size.x - inset),
                                    random.uniform(bounds.position.y + inset, bounds.position.y + bounds.size.y - inset)};
            },
            // chunk:adopt(entity) -> the entity, now a member of the chunk
            "adopt", [adopted](const ChunkContext& chunk, const engine::ecs::Entity entity) { return adopted(chunk, entity); },
            // chunk:spawn_enemy(id, position) -> the chunk's new enemy, or nil (unknown id)
            "spawn_enemy", [adopted](const ChunkContext& chunk, const std::string& id, const sf::Vector2f& position) {
                chunk.checkOpen("spawn_enemy");
                return adopted(chunk, spawnEnemy(*chunk.world, id, position));
            },
            // chunk:spawn_scrap(value, position) -> scrap that stays until collected
            "spawn_scrap", [adopted](const ChunkContext& chunk, const int value, const sf::Vector2f& position) {
                chunk.checkOpen("spawn_scrap");
                if (value <= 0) throw std::runtime_error("chunk:spawn_scrap: the value must be above 0");
                return adopted(chunk, spawnScrap(*chunk.world, value, position, inventory::Pickup::Forever));
            },
            // chunk:spawn_loot(table, position) -> what the loot table gave (a list), lying
            // until collected, rolled at the tier of the chunk's distance from the start
            "spawn_loot", [adopted](const ChunkContext& chunk, const std::string& table, const sf::Vector2f& position) {
                chunk.checkOpen("spawn_loot");
                std::vector<engine::ecs::Entity> kept;
                for (const auto entity : spawnLoot(*chunk.world, table, position, std::nullopt, inventory::Pickup::Forever)) {
                    if (const auto made = adopted(chunk, entity)) kept.push_back(*made);
                }
                return sol::as_table(kept);
            },
            // chunk:spawn_body(kind, position [, options]) -> the chunk's new body, or nil (unknown kind)
            "spawn_body", [adopted](const ChunkContext& chunk, const std::string& kind, const sf::Vector2f& position,
                                    const sol::optional<sol::table> options) {
                chunk.checkOpen("spawn_body");
                return adopted(chunk, spawnBody(*chunk.world, kind, position, placementOf(options, "chunk:spawn_body")));
            });

        // what a structure's plan function gets (see CUSTOM_ENTITIES.md, Structures)
        using engine::spatial::StructurePiece;
        lua.new_usertype<StructurePlan>("StructurePlan", sol::no_constructor,
            "id", sol::readonly_property([](const StructurePlan& plan) { return plan.structure->id; }),
            "center", sol::readonly_property([](const StructurePlan& plan) { return plan.structure->center; }),
            "distance", sol::readonly_property([](const StructurePlan& plan) { return plan.structure->distance; }),
            "reach", sol::readonly_property([](const StructurePlan& plan) { return plan.reach; }),
            "piece_count", sol::readonly_property([](const StructurePlan& plan) { return plan.structure->pieces.size(); }),
            // plan:body(kind, position [, { scale, rotation, velocity, spin }]) -> the kind's
            // table (bodies.kinds[kind]), for what the plan lays out around it
            "body", [](const StructurePlan& plan, const std::string& kind, const sf::Vector2f& position,
                       const sol::optional<sol::table> options, sol::this_state state) {
                plan.checkOpen("body");
                const auto found = world::bodyKind(sol::state_view(state.lua_state()), kind);
                if (!found) throw std::runtime_error("plan:body: no body kind '" + kind + "' (bodies.define makes one)");
                const auto placement = placementOf(options, "plan:body");
                plan.add({.recipe = {.kind = recipeKindName(RecipeKind::Body), .id = kind, .position = position,
                                     .rotation = placement.rotation, .velocity = placement.velocity,
                                     .spin = placement.spin, .scale = placement.scale,
                                     // what its make draws from, from the sector's stream like everything else here
                                     .seed = engine::core::random().integer<std::uint64_t>(
                                         1, std::numeric_limits<std::uint64_t>::max())},
                          .radius = found->get_or("radius", world::DefaultBodyRadius) * placement.scale});
                return *found;
            },
            // plan:enemy(id, position)
            "enemy", [](const StructurePlan& plan, const std::string& id, const sf::Vector2f& position) {
                plan.checkOpen("enemy");
                plan.add({.recipe = {.kind = recipeKindName(RecipeKind::Enemy), .id = id, .position = position},
                          .radius = 64.f});
            },
            // plan:scrap(value, position)
            "scrap", [](const StructurePlan& plan, const int value, const sf::Vector2f& position) {
                plan.checkOpen("scrap");
                if (value <= 0) throw std::runtime_error("plan:scrap: the value must be above 0");
                plan.add({.recipe = {.kind = recipeKindName(RecipeKind::Scrap), .position = position, .data = value},
                          .radius = 16.f});
            });

        // body kinds: bodies.define and bodies.kinds (World/BodyRegistry.h), and what
        // a kind's make(body) and on_death(body) get
        installBodyRegistry(lua);
        lua.new_usertype<BodyContext>("BodyContext", sol::no_constructor,
            "world", sol::readonly_property([](const BodyContext& body) -> engine::World& { return *body.world; }),
            "ecs", sol::readonly_property([](const BodyContext& body) -> engine::ecs::ECS& { return body.world->getECS(); }),
            "entity", sol::readonly_property([](const BodyContext& body) { return body.entity; }),
            "kind", sol::readonly_property([](const BodyContext& body) { return body.kind; }),
            "scale", sol::readonly_property([](const BodyContext& body) { return body.scale; }),
            "seed", sol::readonly_property([](const BodyContext& body) { return static_cast<std::int64_t>(body.seed); }),
            // where it is (its Transform's position)
            "position", sol::readonly_property([](const BodyContext& body) {
                const auto* transform = body.world->getECS().tryGetComponent<engine::ecs::Transform>(body.entity);
                return transform ? transform->getPosition() : sf::Vector2f{};
            }),
            // on_death: who killed it (nil when unknown)
            "killer", sol::readonly_property([](const BodyContext& body) {
                return body.killer == engine::ecs::NullEntity ? std::nullopt : std::optional(body.killer);
            }));

        lua.new_usertype<engine::World>("World", sol::no_constructor,
            "game", sol::readonly_property([&game](engine::World&) -> Game& { return game; }),
            "ecs", sol::property(&engine::World::getECS),
            "spatial", sol::property(sol::resolve<engine::spatial::SpatialIndex&()>(&engine::World::getSpatialIndex)),
            // the old name, so existing scripts keep working
            "quadtree", sol::property(sol::resolve<engine::spatial::SpatialIndex&()>(&engine::World::getSpatialIndex)),
            "chunks", sol::readonly_property([](engine::World& world) { return ChunksView{&world}; }),
            "event_dispatcher", sol::property(&engine::World::getEventDispatcher),
            "main_window", sol::property(&engine::World::getMainWindow),
            "collision_detector", sol::readonly_property([&game](engine::World&) -> engine::physics::OpenCLCollisionDetector& {
                return game.getCollisionDetector();
            }),
            // world:is_on_screen(position [, margin]): inside the camera's view, grown by
            // margin px on every side (negative shrinks it)
            // world:nearest_enemy(position [, on_screen_only = true]) -> the closest enemy, or nil
            "nearest_enemy", [](engine::World& world, const sf::Vector2f& position, const sol::optional<bool> onScreenOnly) {
                const auto enemy = combat::nearestEnemy(world, position, onScreenOnly.value_or(true));
                return enemy == engine::ecs::NullEntity ? std::nullopt : std::optional(enemy);
            },
            // world:spawn_pickup(sprite, position, on_collect [, {life, magnetic, scale, glow,
            // interact, label}]) -> the pickup. on_collect(context) runs when the ship flies
            // over it (with interact: when E is pressed next to it, under a "Press E to pick
            // up <label>" prompt); return false to leave it lying there (nothing, or true, takes it)
            "spawn_pickup", [](engine::World& world, const std::string& sprite, const sf::Vector2f& position,
                               sol::protected_function onCollect, sol::optional<sol::table> options) {
                inventory::Pickup pickup;
                inventory::PickupLook look;
                if (options) {
                    pickup.lifeLeft = options->get_or("life", pickup.lifeLeft);
                    pickup.magnetic = options->get_or("magnetic", pickup.magnetic);
                    look.scale = options->get_or("scale", look.scale);
                    look.glow = options->get_or("glow", look.glow);
                    pickup.interact = options->get_or("interact", pickup.interact);
                    pickup.label = options->get_or("label", pickup.label);
                }
                pickup.onCollect = [onCollect = std::move(onCollect)](inventory::PickupContext& context) {
                    const auto result = onCollect(context);
                    if (!engine::scripting::checkLuaResult(result, "spawn_pickup on_collect")) return false;
                    return lua::booleanAnswer(result, "spawn_pickup on_collect").value_or(true);
                };
                return inventory::spawnPickup(world, position, sprite, std::move(pickup), look);
            },
            // world:spawn_enemy(id, position) -> the new enemy, or nil (unknown id, or it failed)
            "spawn_enemy", [](engine::World& world, const std::string& id, const sf::Vector2f& position) {
                const auto enemy = spawnEnemy(world, id, position);
                return enemy == engine::ecs::NullEntity ? std::nullopt : std::optional(enemy);
            },
            // world:spawn_body(kind, position [, { scale, rotation, velocity, spin, seed }])
            // -> the body, or nil for an unknown kind (or when its make failed)
            "spawn_body", [](engine::World& world, const std::string& kind, const sf::Vector2f& position,
                             const sol::optional<sol::table> options) {
                const auto body = spawnBody(world, kind, position, placementOf(options, "spawn_body"));
                return body == engine::ecs::NullEntity ? std::nullopt : std::optional(body);
            },
            // world:spawn_scrap(value, position [, life]) -> scrap for the shop, gone after
            // life seconds (math.huge keeps it until it is collected)
            "spawn_scrap", [](engine::World& world, const int value, const sf::Vector2f& position, const sol::optional<float> life) {
                if (value <= 0) throw std::runtime_error("spawn_scrap: the value must be above 0");
                const auto scrap = spawnScrap(world, value, position, life.value_or(inventory::Pickup{}.lifeLeft));
                return scrap == engine::ecs::NullEntity ? std::nullopt : std::optional(scrap);
            },
            // world:spawn_loot(table, position [, { tier, life }]) -> what the loot table gave
            // (a list): by default rolled at the tier of how far out `position` is, gone after
            // `life` seconds (15; math.huge keeps it until it is collected)
            "spawn_loot", [](engine::World& world, const std::string& table, const sf::Vector2f& position,
                             const sol::optional<sol::table> options) {
                std::optional<int> tier;
                float life = inventory::Pickup{}.lifeLeft;
                if (options) {
                    if (const sol::optional<int> chosen = (*options)["tier"]) tier = *chosen;
                    life = options->get_or("life", life);
                }
                return sol::as_table(spawnLoot(world, table, position, tier, life));
            },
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
