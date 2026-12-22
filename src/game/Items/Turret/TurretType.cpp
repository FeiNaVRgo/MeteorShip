#include "game/Items/Turret/TurretType.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <string_view>
#include <utility>

#include <sol/sol.hpp>
#include <SFML/Graphics/Image.hpp>

#include "engine/Assets/AssetManager.h"
#include "engine/Core/Log.h"
#include "engine/ECS/World.h"
#include "engine/Files/Json.h"
#include "engine/Scripting/LuaHook.h"
#include "engine/Scripting/ScriptManager.h"
#include "game/Content/Catalog.h"
#include "game/Content/DefinitionJson.h"
#include "game/Content/LoadContext.h"
#include "game/Saves/RunState.h"

namespace ms::items {
    using namespace inventory;
    using content::LoadContext;
    using engine::files::json::readFields;
    using engine::scripting::LuaAnswer;
    using engine::scripting::luaHook;

    // ---- its file ----

    namespace {
        // draws a sprite from a turret's stats for turrets without an "icon"
        constexpr std::string_view TurretLookScript = "scripts/lua/turrets/look.lua";

        // a float stat as the number its JSON wrote: 0.45f would reach Lua as 0.4499999881,
        // and a look's "under 0.45" would then go the other way
        double asWritten(const float value) {
            char text[32];
            const auto written = std::to_chars(text, text + sizeof text, value);
            double result = value;
            (void)std::from_chars(text, written.ptr, result);
            return result;
        }

        // The sprite the look script's draw_turret(id, stats) returns for this turret, added
        // as "Turret-<id>". nullopt (and logged) when the script is missing or fails; the
        // turret then has no icon. Each turret is tried, so one bad one doesn't stop the rest.
        std::optional<sf::Sprite> drawnTurretIcon(const LoadContext& context, const std::string& id, const TurretStats& stats) {
            const std::string what = "draw_turret for turret '" + id + "'";
            try {
                const auto draw = context.scripts.function(std::string(TurretLookScript), "draw_turret");
                auto* function = draw.get();
                if (function == nullptr) {
                    engine::log::writeOnce<engine::log::Level::Error>(
                        "draw_turret missing", "{} does not define draw_turret; turrets without an icon have none",
                        TurretLookScript);
                    return std::nullopt;
                }
                const sol::table table = context.scripts.state().create_table_with(
                    "shuffle", stats.shuffle,
                    "spells_per_cast", stats.spellsPerCast,
                    "cast_delay", asWritten(stats.castDelay),
                    "recharge_time", asWritten(stats.rechargeTime),
                    "mana_max", asWritten(stats.manaMax),
                    "mana_charge_speed", asWritten(stats.manaChargeSpeed),
                    "capacity", stats.capacity,
                    "spread", asWritten(stats.spread),
                    "speed_multiplier", asWritten(stats.speedMultiplier));
                const auto answer = engine::scripting::callLua(*function, what, id, table);
                if (!answer.ran()) return std::nullopt;
                const auto image = answer.as<sf::Image>();
                if (!image) {
                    engine::log::error("Lua {} must return an sf.Image", what);
                    return std::nullopt;
                }
                return context.assets.addSprite("Turret-" + id, *image).sprite;
            } catch (const std::exception& error) {
                engine::log::writeOnce<engine::log::Level::Error>(
                    "turret look " + id, "Lua {} failed: {}", what, error.what());
                return std::nullopt;
            }
        }

        // What a turret's "target" function returned: an entity (aim at it), an
        // sf.Vector2f (aim there) or nil (no target: hold fire). Anything else is logged
        // once and counts as no answer, as a failed call does: the nearest enemy is used.
        std::optional<TurretTarget> turretTargetAnswer(const LuaAnswer& answer) {
            if (!answer.ran()) return std::nullopt;
            if (answer.nothing()) return TurretTarget{};
            if (const auto entity = answer.as<engine::ecs::Entity>()) return TurretTarget{.entity = *entity};
            if (const auto point = answer.as<sf::Vector2f>()) return TurretTarget{.point = *point};
            answer.mustReturn("an entity, an sf.Vector2f or nil");
            return std::nullopt;
        }
    }

    TurretDefinition ItemType<Turret>::read(const Reader& file, content::ItemDefinition common, const LoadContext& context) {
        if (file.has("spell_slots")) file.fail("'spell_slots' was removed; set 'stats.capacity' instead");
        const auto stats = readFields<TurretStats>(file.child("stats"));
        auto icon = file.has("icon") ? context.icon(file) : drawnTurretIcon(context, common.id, stats);
        Turret turret{file.required<std::string>("name"), std::move(icon), stats};
        turret.setDescription(file.get<std::string>("description", {}));
        turret.setTargetMode(file.get("target_mode", TurretTargetMode::Automatic));
        turret.setEffects(context.effects(file));
        turret.setFireSound(file.get<std::string>("fire_sound", "shoot"),
                            std::clamp(file.get("fire_volume", 0.4f), 0.f, 1.f));

        if (const auto name = file.optional<std::string>("on_fire")) {
            // the turret fires only when the function returns true; on error it doesn't
            turret.setOnFireHook(luaHook(context.function(file, *name, "turret on_fire"),
                                         "turret on_fire '" + *name + "'", &LuaAnswer::isTrue));
        }
        if (const auto name = file.optional<std::string>("spread_function")) {
            // where each shot goes (radians) instead of a random angle within the spread
            turret.setSpreadFunction(luaHook(context.function(file, *name, "turret spread"),
                                             "turret spread_function '" + *name + "' (" + file.where() + ")",
                                             &LuaAnswer::number));
        }
        if (const auto name = file.optional<std::string>("target")) {
            // what it aims at in automatic mode; on error the nearest enemy, and the
            // function is switched off until F5
            turret.setTargetPicker(luaHook(context.function(file, *name, "turret target"),
                                           "turret target '" + *name + "' (" + file.where() + ")",
                                           turretTargetAnswer));
        }
        return {std::move(common), std::move(turret), file.get<std::vector<std::string>>("spells", {})};
    }

    void ItemType<Turret>::resolve(TurretDefinition& definition, const content::Catalog& catalog) {
        for (std::size_t slot = 0; slot < definition.spells.size(); ++slot) {
            const auto* spell = catalog.find<Spell>(definition.spells[slot]);
            if (!spell) {
                engine::log::warn("Turret '{}' references unknown spell '{}'", definition.id, definition.spells[slot]);
            } else if (!definition.item.setSpell(slot, *spell)) {
                engine::log::warn("Turret '{}' does not have enough spell slots for its deck", definition.id);
                break;
            }
        }
    }

    // ---- its card ----

    ItemInfo ItemType<Turret>::describe(const Turret& turret) {
        const auto& stats = turret.getStats();
        // its slots in the order it fires them
        std::vector<SlotInfo> slots;
        for (const auto& spell : turret.getSpells()) {
            slots.push_back(spell ? SlotInfo{.full = true, .look = std::string(ItemType<Spell>::lookOf(*spell)), .icon = spell->getIcon()}
                                  : SlotInfo{});
        }
        ItemInfo info{.name = turret.getName(), .kind = "Turret", .look = "turret", .titleColor = "cyan",
                      .description = turret.getDescription(), .slots = std::move(slots), .icon = turret.getIcon()};
        auto& lines = info.stats;
        const auto add = [&lines](std::string label, std::string value) {
            lines.push_back({std::move(label), std::move(value)});
        };
        add("Shuffle", stats.shuffle ? "Yes" : "No");
        add("Spells/cast", std::to_string(stats.spellsPerCast));
        add("Cast delay", formatNumber(stats.castDelay) + " s");
        add("Recharge time", formatNumber(stats.rechargeTime) + " s");
        add("Mana max", formatNumber(stats.manaMax));
        add("Mana charge", formatNumber(stats.manaChargeSpeed) + "/s");
        add("Capacity", std::to_string(stats.capacity));
        add("Spread", formatNumber(stats.spread) + Degrees);
        add("Speed", "x" + formatNumber(stats.speedMultiplier));
        add("Aim", turret.getTargetMode() == TurretTargetMode::Automatic ? "Automatic" : "Manual (mouse)");
        add("Mana", std::format("{:.0f} / {:.0f}", std::floor(turret.getMana()), stats.manaMax));
        if (turret.getRechargeRemaining() > 0.f) add("Recharging", formatNumber(turret.getRechargeRemaining()) + " s");
        return info;
    }

    // ---- a saved run ----

    TurretSave ItemType<Turret>::save(const Turret& turret) {
        TurretSave saved{.id = turret.getId(),
                         .spells = {},
                         .manual = turret.getTargetMode() == TurretTargetMode::Manual,
                         .mana = turret.getMana()};
        for (const auto& slot : turret.getSpells()) {
            saved.spells.push_back(slot ? std::optional(ItemType<Spell>::save(*slot)) : std::nullopt);
        }
        return saved;
    }

    void ItemType<Turret>::restore(Turret& turret, const TurretSave& saved, const content::Catalog& catalog) {
        for (std::size_t slot = 0; slot < turret.capacity(); ++slot) {
            const auto* entry = slot < saved.spells.size() && saved.spells[slot] ? &*saved.spells[slot] : nullptr;
            if (auto spell = entry ? saves::loadItemAs<Spell>(catalog, *entry) : std::nullopt) {
                (void)turret.setSpell(slot, std::move(*spell));
            } else {
                (void)turret.clearSpell(slot);
            }
        }
        turret.setTargetMode(saved.manual ? TurretTargetMode::Manual : TurretTargetMode::Automatic);
        if (saved.mana) turret.setMana(*saved.mana);
    }
}
