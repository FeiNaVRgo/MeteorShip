#include "game/Content/TraitDefinition.h"

#include <string>
#include <utility>
#include <vector>

#include "engine/Files/Json.h"
#include "engine/Input/Bindings.h"
#include "engine/Scripting/ScriptManager.h"
#include "game/Content/LoadContext.h"
#include "game/Inventory/ItemInfo.h"
#include "game/Lua/TraitHooks.h"
#include "game/Ship/Traits.h"

namespace ms::content {
    namespace {
        using engine::files::json::Object;
        using engine::files::json::Reader;

        ship::ShipStats readStats(const Reader& stats) {
            ship::ShipStats read;
            for (const auto& [key, value] : stats.object()) {
                const std::string name(key);
                const auto* stat = ship::findShipStat(name);
                if (!stat) stats.fail("'stats' has no '" + name + "'");
                read.*stat->value = stats.nonNegative<float>(name, 1.f);
            }
            return read;
        }

        ship::Ability readAbility(const Reader& file, const Reader& json, const LoadContext& context) {
            ship::Ability ability{.name = json.required<std::string>("name"),
                                  .cooldown = json.nonNegative<float>("cooldown", 0.f),
                                  .duration = json.nonNegative<float>("duration", 0.f)};
            if (ability.name.empty()) json.fail("an ability needs a 'name'");
            const std::string what = "ability '" + ability.name + "'";
            if (const auto key = json.optional<std::string>("key")) {
                ability.key = engine::input::parseInput(*key);
                if (!ability.key) json.fail(what + ": no key or mouse button '" + *key + "'");
            }
            const std::string where = what + " (" + file.where() + ")";
            ability.use = lua::abilityUse(context.function(file, json.required<std::string>("use"), what + " use"), where);
            if (const auto end = json.optional<std::string>("on_end")) {
                ability.end = lua::abilityEnd(context.function(file, *end, what + " on_end"), where + " on_end");
            }
            return ability;
        }
    }

    std::shared_ptr<const ship::Trait> readTrait(const Reader& file, const LoadContext& context) {
        if (!file.has("stats") && !file.has("behavior") && !file.has("abilities")) return nullptr;
        ship::Trait trait;
        if (file.has("stats")) trait.stats = readStats(file.child("stats"));
        if (file.has("behavior")) {
            const auto behavior = file.child("behavior");
            for (const auto& [key, value] : behavior.object()) {
                const std::string hook(key);
                const auto name = behavior.required<std::string>(hook);
                if (!lua::setTraitHook(trait, hook, context.function(file, name, hook), hook + " '" + name + "' (" + file.where() + ")")) {
                    file.fail("'behavior' has no '" + hook + "'");
                }
            }
        }
        for (const auto& ability : file.get<std::vector<Object>>("abilities", {})) {
            trait.abilities.push_back(readAbility(file, Reader(ability, file.where()), context));
        }
        return std::make_shared<const ship::Trait>(std::move(trait));
    }

    void checkDescription(const Reader& file, const std::string_view description) {
        if (!inventory::textAt(description, 1.f)) file.fail("'description': what is in {} must be a number");
    }
}
