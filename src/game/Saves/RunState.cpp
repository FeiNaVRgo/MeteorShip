#include "game/Saves/RunState.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <utility>

#include <boost/json.hpp>

#include "engine/ECS/Body.h"
#include "engine/Physics/Rigidbody.h"
#include "engine/ECS/Transform.h"
#include "engine/Core/Log.h"
#include "engine/Saves/Serialization.h"
#include "game/Combat/Health.h"
#include "game/Inventory/Pickup.h"
#include "game/Content/Catalog.h"
#include "game/World/ChunkSystem.h"

namespace ms::saves {
    namespace savestate = engine::saves;
    using engine::spatial::EntityRecipe;
    using world::RecipeKind;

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

    std::optional<inventory::Spell> loadSpell(const content::Catalog& catalog, const SpellSave& saved) {
        const auto* known = catalog.findSpell(saved.id);
        if (!known) {
            engine::log::writeOnce<engine::log::Level::Warn>(
                "saved spell " + saved.id, "The saved run has spell '{}', which no definition has any more; it is left out",
                saved.id);
            return std::nullopt;
        }
        inventory::Spell spell = *known;
        // casts it had left; a spell with unlimited uses stays unlimited
        if (saved.uses && spell.getStats().uses) spell.getStats().uses = std::max(0, *saved.uses);
        return spell;
    }

    std::optional<inventory::Turret> loadTurret(const content::Catalog& catalog, const TurretSave& saved) {
        const auto* known = catalog.findTurret(saved.id);
        if (!known) {
            engine::log::writeOnce<engine::log::Level::Warn>(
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

    void loadInventory(const content::Catalog& catalog, const RunSave& run, inventory::Inventory& inventory) {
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
        if (auto recipe = world::ChunkSystem::describe(ecs, entity)) return recipe;
        const auto* transform = ecs.tryGetComponent<engine::ecs::Transform>(entity);
        if (!transform) return std::nullopt;
        EntityRecipe recipe{.position = transform->getPosition(), .rotation = transform->getRotation().asDegrees()};
        if (const auto* body = ecs.tryGetComponent<engine::physics::Rigidbody>(entity)) {
            recipe.velocity = body->velocity;
            recipe.spin = body->spin;
        }

        // a body its kind keeps whole in memory: made again from its kind and seed (what a
        // script changed on it since, such as a black hole's growth, starts over)
        if (const auto* body = ecs.tryGetComponent<engine::ecs::Body>(entity)) {
            const auto* health = ecs.tryGetComponent<combat::Health>(entity);
            if (body->kind.empty() || (health && health->dead)) return std::nullopt;
            recipe.kind = world::recipeKindName(RecipeKind::Body);
            recipe.id = body->kind;
            recipe.scale = body->scale;
            recipe.seed = body->seed;
            if (health) recipe.data = health->current;
            return recipe;
        }

        const auto* pickup = ecs.tryGetComponent<inventory::Pickup>(entity);
        // a script's pickup does what its Lua function says, which a file can't hold
        if (!pickup || pickup->taken || pickup->onCollect) return std::nullopt;
        recipe.life = pickup->lifeLeft;
        if (pickup->holdsItem()) {
            ItemSave item;
            if (pickup->spell) item.spell = saveSpell(*pickup->spell);
            if (pickup->turret) item.turret = saveTurret(*pickup->turret);
            if ((item.spell && item.spell->id.empty()) || (item.turret && item.turret->id.empty())) return std::nullopt;
            recipe.kind = world::recipeKindName(RecipeKind::Item);
            recipe.velocity = pickup->velocity; // a thrown item glides out
            recipe.data = itemData(item);
            return recipe;
        }
        if (pickup->scrap > 0 && !pickup->interact) {
            recipe.kind = world::recipeKindName(RecipeKind::Scrap);
            recipe.data = pickup->scrap;
            return recipe;
        }
        return std::nullopt;
    }

    boost::json::value itemData(const ItemSave& item) { return savestate::encode(item); }

    std::optional<ItemSave> readItemData(const boost::json::value& data) {
        try {
            ItemSave item;
            savestate::detail::from_json_into(data, item);
            return item;
        } catch (const std::exception& error) {
            engine::log::writeOnce<engine::log::Level::Warn>("saved item", "A saved item can't be read: {}", error.what());
            return std::nullopt;
        }
    }

    std::optional<EntitySave> toSave(const EntityRecipe& recipe) {
        // the file keeps a kind as its number (RecipeKind), and its data in the fields below
        const auto kind = world::recipeKindOf(recipe.kind);
        if (!kind) return std::nullopt;
        EntitySave saved{.kind = static_cast<int>(*kind),
                         .id = recipe.id,
                         .value = 0,
                         .position = {recipe.position.x, recipe.position.y},
                         .rotation = recipe.rotation,
                         .velocity = {recipe.velocity.x, recipe.velocity.y},
                         .health = 0.f,
                         .spin = recipe.spin,
                         .scale = recipe.scale,
                         .seed = recipe.seed,
                         .life = lifeOf(recipe.life),
                         .item = {}};
        const bool number = recipe.data.is_number();
        switch (*kind) {
            case RecipeKind::Enemy:
            case RecipeKind::Body: saved.health = number ? recipe.data.to_number<float>() : 0.f; break;
            case RecipeKind::Scrap: saved.value = number ? recipe.data.to_number<int>() : 0; break;
            case RecipeKind::Item: saved.item = readItemData(recipe.data); break;
        }
        return saved;
    }

    std::optional<EntityRecipe> fromSave(const EntitySave& saved) {
        // a kind this build doesn't know (a newer save) is left out
        if (saved.kind < 0 || saved.kind > static_cast<int>(RecipeKind::Item)) return std::nullopt;
        const auto kind = static_cast<RecipeKind>(saved.kind);
        EntityRecipe recipe{.kind = world::recipeKindName(kind),
                            .id = saved.id,
                            .position = {saved.position.x, saved.position.y},
                            .rotation = saved.rotation,
                            .velocity = {saved.velocity.x, saved.velocity.y},
                            .spin = saved.spin,
                            .scale = saved.scale,
                            .seed = saved.seed};
        if (saved.life) recipe.life = *saved.life;
        switch (kind) {
            case RecipeKind::Enemy:
            case RecipeKind::Body: recipe.data = saved.health; break;
            case RecipeKind::Scrap: recipe.data = saved.value; break;
            case RecipeKind::Item:
                if (saved.item) recipe.data = itemData(*saved.item);
                break;
        }
        return recipe;
    }

    std::vector<ChunkSaveData> toSave(const std::vector<engine::spatial::ChunkRecord>& records) {
        std::vector<ChunkSaveData> chunks;
        chunks.reserve(records.size());
        for (const auto& record : records) {
            ChunkSaveData chunk{.x = record.coord.x, .y = record.coord.y, .generator = record.generator, .entities = {}};
            for (const auto& recipe : record.recipes) {
                if (auto saved = toSave(recipe)) chunk.entities.push_back(std::move(*saved));
            }
            chunks.push_back(std::move(chunk));
        }
        return chunks;
    }

    std::vector<engine::spatial::ChunkRecord> fromSave(const std::vector<ChunkSaveData>& chunks) {
        std::vector<engine::spatial::ChunkRecord> records;
        records.reserve(chunks.size());
        for (const auto& chunk : chunks) {
            engine::spatial::ChunkRecord record{.coord = {chunk.x, chunk.y}, .generator = chunk.generator, .recipes = {}};
            for (const auto& entity : chunk.entities) {
                if (auto recipe = fromSave(entity)) record.recipes.push_back(std::move(*recipe));
            }
            records.push_back(std::move(record));
        }
        return records;
    }
}
