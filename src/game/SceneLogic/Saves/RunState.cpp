#include "game/SceneLogic/Saves/RunState.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <utility>

#include <boost/json.hpp>

#include "engine/Components/Body.h"
#include "engine/Components/Rigidbody.h"
#include "engine/Components/Transform.h"
#include "engine/Utility/Log.h"
#include "engine/Utility/SaveState/Serialization.h"
#include "game/Components/Health.h"
#include "game/Components/Pickup.h"
#include "game/SceneLogic/Catalog.h"
#include "game/Systems/Spatial/ChunkSystem.h"

namespace ms::scene_logic::saves {
    namespace savestate = engine::utility::savestate;
    using engine::systems::EntityRecipe;

    namespace {
        // life as the save writes it: none for "stays"
        std::optional<float> lifeOf(const float life) {
            return std::isfinite(life) ? std::optional(std::max(0.f, life)) : std::nullopt;
        }
    }

    SpellSave saveSpell(const inventory::Spell& spell) {
        return {.id = spell.getId(), .uses = spell.getStats().uses};
    }

    TurretSave saveTurret(const inventory::Turret& turret) {
        TurretSave saved{.id = turret.getId(),
                         .spells = {},
                         .manual = turret.getTargetMode() == inventory::TurretTargetMode::Manual,
                         .mana = turret.getMana()};
        for (const auto& slot : turret.getSpells()) {
            saved.spells.push_back(slot ? std::optional(saveSpell(*slot)) : std::nullopt);
        }
        return saved;
    }

    std::optional<inventory::Spell> loadSpell(const Catalog& catalog, const SpellSave& saved) {
        const auto* known = catalog.findSpell(saved.id);
        if (!known) {
            engine::logging::writeOnce<engine::logging::Level::Warn>(
                "saved spell " + saved.id, "The saved run has spell '{}', which no definition has any more; it is left out",
                saved.id);
            return std::nullopt;
        }
        inventory::Spell spell = *known;
        // casts it had left; a spell with unlimited uses stays unlimited
        if (saved.uses && spell.getStats().uses) spell.getStats().uses = std::max(0, *saved.uses);
        return spell;
    }

    std::optional<inventory::Turret> loadTurret(const Catalog& catalog, const TurretSave& saved) {
        const auto* known = catalog.findTurret(saved.id);
        if (!known) {
            engine::logging::writeOnce<engine::logging::Level::Warn>(
                "saved turret " + saved.id, "The saved run has turret '{}', which no definition has any more; it is left out",
                saved.id);
            return std::nullopt;
        }
        inventory::Turret turret = *known;
        // the slots as they were, not as the file loads it
        for (std::size_t slot = 0; slot < turret.capacity(); ++slot) {
            const auto* entry = slot < saved.spells.size() && saved.spells[slot] ? &*saved.spells[slot] : nullptr;
            if (const auto spell = entry ? loadSpell(catalog, *entry) : std::nullopt) {
                (void)turret.setSpell(slot, *spell);
            } else {
                (void)turret.clearSpell(slot);
            }
        }
        turret.setTargetMode(saved.manual ? inventory::TurretTargetMode::Manual : inventory::TurretTargetMode::Automatic);
        if (saved.mana) turret.setMana(*saved.mana);
        return turret;
    }

    void saveInventory(const inventory::Inventory& inventory, RunSave& run) {
        const auto loadout = inventory.saveLoadout();
        run.spells.clear();
        run.turrets.clear();
        for (const auto& slot : loadout.spells) run.spells.push_back(slot ? std::optional(saveSpell(*slot)) : std::nullopt);
        for (const auto& mount : loadout.turrets) {
            run.turrets.push_back(mount ? std::optional(saveTurret(*mount)) : std::nullopt);
        }
    }

    void loadInventory(const Catalog& catalog, const RunSave& run, inventory::Inventory& inventory) {
        auto loadout = inventory.saveLoadout();
        for (std::size_t slot = 0; slot < loadout.spells.size() && slot < run.spells.size(); ++slot) {
            if (run.spells[slot]) loadout.spells[slot] = loadSpell(catalog, *run.spells[slot]);
        }
        for (std::size_t mount = 0; mount < loadout.turrets.size() && mount < run.turrets.size(); ++mount) {
            if (run.turrets[mount]) loadout.turrets[mount] = loadTurret(catalog, *run.turrets[mount]);
        }
        inventory.restoreLoadout(loadout);
    }

    std::optional<EntityRecipe> describeForSave(engine::ecs::ECS& ecs, const engine::ecs::Entity entity) {
        if (auto recipe = systems::ChunkSystem::describe(ecs, entity)) return recipe;
        const auto* transform = ecs.tryGetComponent<engine::components::Transform>(entity);
        if (!transform) return std::nullopt;
        EntityRecipe recipe{.position = transform->getPosition(), .rotation = transform->getRotation().asDegrees()};
        if (const auto* body = ecs.tryGetComponent<engine::components::Rigidbody>(entity)) {
            recipe.velocity = body->velocity;
            recipe.spin = body->spin;
        }

        // a body its kind keeps whole in memory: made again from its kind and seed (what a
        // script changed on it since, such as a black hole's growth, starts over)
        if (const auto* body = ecs.tryGetComponent<engine::components::Body>(entity)) {
            const auto* health = ecs.tryGetComponent<components::Health>(entity);
            if (body->kind.empty() || (health && health->dead)) return std::nullopt;
            recipe.kind = EntityRecipe::Kind::Body;
            recipe.id = body->kind;
            recipe.scale = body->scale;
            recipe.seed = body->seed;
            if (health) recipe.health = health->current;
            return recipe;
        }

        const auto* pickup = ecs.tryGetComponent<components::Pickup>(entity);
        // a script's pickup does what its Lua function says, which a file can't hold
        if (!pickup || pickup->taken || pickup->onCollect) return std::nullopt;
        recipe.life = pickup->lifeLeft;
        if (pickup->holdsItem()) {
            ItemSave item;
            if (pickup->spell) item.spell = saveSpell(*pickup->spell);
            if (pickup->turret) item.turret = saveTurret(*pickup->turret);
            if ((item.spell && item.spell->id.empty()) || (item.turret && item.turret->id.empty())) return std::nullopt;
            recipe.kind = EntityRecipe::Kind::Item;
            recipe.velocity = pickup->velocity; // a thrown item glides out
            recipe.data = itemData(item);
            return recipe;
        }
        if (pickup->scrap > 0 && !pickup->interact) {
            recipe.kind = EntityRecipe::Kind::Scrap;
            recipe.value = pickup->scrap;
            return recipe;
        }
        return std::nullopt;
    }

    std::string itemData(const ItemSave& item) { return boost::json::serialize(savestate::encode(item)); }

    std::optional<ItemSave> readItemData(const std::string& data) {
        try {
            ItemSave item;
            savestate::detail::from_json_into(boost::json::parse(data), item);
            return item;
        } catch (const std::exception& error) {
            engine::logging::writeOnce<engine::logging::Level::Warn>("saved item", "A saved item can't be read: {}", error.what());
            return std::nullopt;
        }
    }

    EntitySave toSave(const EntityRecipe& recipe) {
        EntitySave saved{.kind = static_cast<int>(recipe.kind),
                         .id = recipe.id,
                         .value = recipe.value,
                         .position = {recipe.position.x, recipe.position.y},
                         .rotation = recipe.rotation,
                         .velocity = {recipe.velocity.x, recipe.velocity.y},
                         .health = recipe.health,
                         .spin = recipe.spin,
                         .scale = recipe.scale,
                         .seed = recipe.seed,
                         .life = lifeOf(recipe.life),
                         .item = {}};
        if (recipe.kind == EntityRecipe::Kind::Item) saved.item = readItemData(recipe.data);
        return saved;
    }

    EntityRecipe fromSave(const EntitySave& saved) {
        EntityRecipe recipe{.kind = static_cast<EntityRecipe::Kind>(saved.kind),
                            .id = saved.id,
                            .value = saved.value,
                            .position = {saved.position.x, saved.position.y},
                            .rotation = saved.rotation,
                            .velocity = {saved.velocity.x, saved.velocity.y},
                            .health = saved.health,
                            .spin = saved.spin,
                            .scale = saved.scale,
                            .seed = saved.seed};
        if (saved.life) recipe.life = *saved.life;
        if (saved.item) recipe.data = itemData(*saved.item);
        return recipe;
    }

    std::vector<ChunkSaveData> toSave(const std::vector<engine::systems::ChunkRecord>& records) {
        std::vector<ChunkSaveData> chunks;
        chunks.reserve(records.size());
        for (const auto& record : records) {
            ChunkSaveData chunk{.x = record.coord.x, .y = record.coord.y, .generator = record.generator, .entities = {}};
            for (const auto& recipe : record.recipes) chunk.entities.push_back(toSave(recipe));
            chunks.push_back(std::move(chunk));
        }
        return chunks;
    }

    std::vector<engine::systems::ChunkRecord> fromSave(const std::vector<ChunkSaveData>& chunks) {
        std::vector<engine::systems::ChunkRecord> records;
        records.reserve(chunks.size());
        for (const auto& chunk : chunks) {
            engine::systems::ChunkRecord record{.coord = {chunk.x, chunk.y}, .generator = chunk.generator, .recipes = {}};
            for (const auto& entity : chunk.entities) {
                // a kind this build doesn't know (a newer save) is left out
                if (entity.kind < 0 || entity.kind > static_cast<int>(EntityRecipe::Kind::Item)) continue;
                record.recipes.push_back(fromSave(entity));
            }
            records.push_back(std::move(record));
        }
        return records;
    }
}
