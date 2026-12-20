#include "game/Pilots/PilotCards.h"

#include <cctype>
#include <cmath>
#include <exception>
#include <format>
#include <optional>
#include <utility>
#include <vector>

#include "engine/Files/DataPath.h"
#include "engine/Core/Log.h"
#include "engine/Core/Reflection.h"
#include "game/Game.h"
#include "game/Content/Catalog.h"
#include "game/Content/DefinitionLoader.h"
#include "game/Saves/Profiles.h"
#include "game/Saves/Unlocks.h"
#include "game/Ship/Controls.h"

namespace ms::pilots {
    namespace {
        // the items' names, as the catalog has them
        std::string list(const content::Catalog& catalog, const inventory::ItemKind kind, const std::vector<std::string>& ids) {
            std::string text;
            for (const auto& id : ids) {
                const auto* item = catalog.find(kind, id);
                text += (text.empty() ? "" : ", ") + (item ? item->getName() : id);
            }
            return text;
        }

        // "player_ship" -> "Player Ship"
        std::string prettyId(const std::string_view id) {
            std::string text;
            bool wordStart = true;
            for (const char letter : id) {
                if (letter == '_' || letter == '-') {
                    text += ' ';
                    wordStart = true;
                    continue;
                }
                text += wordStart ? static_cast<char>(std::toupper(static_cast<unsigned char>(letter))) : letter;
                wordStart = false;
            }
            return text;
        }

        // what the pilot's ship file says; nullopt (logged once) when it can't be read
        std::optional<content::ShipDefinition> shipOf(const std::string& id) {
            try {
                return content::readShip(engine::files::dataPath("assets/ships/" + id + ".json"));
            } catch (const std::exception& error) {
                engine::log::writeOnce<engine::log::Level::Warn>("pilot card ship " + id, "{}", error.what());
                return std::nullopt;
            }
        }

        int percentOf(const float value) { return static_cast<int>(std::lround((value - 1.f) * 100.f)); }
    }

    PilotCardData describePilot(Game& game, PilotInfo pilot, const int profile) {
        PilotCardData card;
        const auto ship = shipOf(pilot.ship);
        card.portrait = pilot.portrait;
        if (ship) card.ship = ship->sprite;
        if (ship && ship->color) card.shipTint = *ship->color;
        card.shipName = ship && !ship->name.empty() ? ship->name : prettyId(pilot.ship);
        // a run without a save file has every pilot
        card.locked = !saves::isAvailable(game.getProfiles().get(profile), saves::PilotKind, pilot.id, pilot.locked);

        // the ship as this pilot flies it
        const auto& flies = pilot.shipStats;
        const auto whole = [](const float value) { return std::format("{}", std::lround(value)); };
        card.shipNumbers = {{"HULL", whole(ship ? ship->health * flies.hull : 0.f)},
                            {"SPEED", whole(ship ? ship->handling.maxSpeed * flies.speed : 0.f)},
                            {"TURN", whole(ship ? ship->handling.turnRate * flies.handling : 0.f)},
                            {"MOUNTS", std::to_string(ship ? ship->turretMounts.size() : 0)}};

        const auto& run = pilot.stats;
        card.stats = {{"HULL", percentOf(flies.hull)},
                      {"SPEED", percentOf(flies.speed)},
                      {"HANDLING", percentOf(flies.handling)},
                      {"DAMAGE", percentOf(run.damage)},
                      {"FIRE RATE", percentOf(run.fireRate)},
                      {"MANA", percentOf(run.manaRecharge)},
                      {"SCRAP", percentOf(run.scrapGain)},
                      {"REACH", percentOf(flies.pickupRange)}};

        for (const auto& ability : pilot.abilities) {
            std::string detail;
            if (ability.cooldown > 0.f) detail = std::format("{:g} s cooldown", ability.cooldown);
            if (ability.duration > 0.f) detail += std::format("{}lasts {:g} s", detail.empty() ? "" : ", ", ability.duration);
            const auto input = ship::abilityInput(game.getControls(), ability.key, ability.action);
            if (!input) detail += detail.empty() ? "no key" : ", no key";
            card.abilities.push_back({.key = input ? engine::input::inputName(*input) : std::string{},
                                      .name = ability.name,
                                      .detail = std::move(detail)});
        }

        if (!pilot.turrets && !pilot.spells) {
            card.kit = "Standard kit";
        } else {
            const auto& catalog = game.getCatalog();
            using inventory::ItemKind;
            const auto turrets = list(catalog, ItemKind::Turret, pilot.turrets.value_or(std::vector<std::string>{}));
            const auto spells = list(catalog, ItemKind::Spell, pilot.spells.value_or(std::vector<std::string>{}));
            card.kit = turrets.empty() && spells.empty() ? "Nothing"
                     : spells.empty()                    ? turrets
                     : turrets.empty()                   ? spells
                                                         : turrets + "; " + spells;
        }
        card.pilot = std::move(pilot);
        return card;
    }
}
