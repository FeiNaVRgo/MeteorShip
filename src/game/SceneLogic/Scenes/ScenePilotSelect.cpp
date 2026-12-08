#include "game/SceneLogic/Scenes/ScenePilotSelect.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <exception>
#include <format>
#include <utility>
#include <vector>

#include "engine/Utility/DataPath.h"
#include "engine/Utility/Json.h"
#include "engine/Utility/Log.h"
#include "engine/Utility/Reflection.h"
#include "game/Game.h"
#include "game/SceneLogic/Catalog.h"
#include "game/SceneLogic/Saves/Profiles.h"
#include "game/SceneLogic/Saves/Unlocks.h"
#include "game/Scripting/Unlocks.h"
#include "game/UI/Ui.h"

namespace ms::scene_logic::scenes {
    namespace {
        // the items' names, as the catalog has them
        std::string list(const Catalog& catalog, const std::vector<std::string>& ids, const bool turrets) {
            std::string text;
            for (const auto& id : ids) {
                const auto* turret = turrets ? catalog.findTurret(id) : nullptr;
                const auto* spell = turrets ? nullptr : catalog.findSpell(id);
                text += (text.empty() ? "" : ", ") + (turret ? turret->getName() : spell ? spell->getName() : id);
            }
            return text;
        }

        // "+25% speed" for a stat that isn't 1
        void addStat(std::vector<std::pair<std::string, bool>>& lines, const float value, const char* name) {
            const int percent = static_cast<int>(std::lround((value - 1.f) * 100.f));
            if (percent != 0) lines.emplace_back(std::format("{:+}% {}", percent, name), percent > 0);
        }

        // the ship file's "sprite" and "color", without running its scripts
        std::pair<std::string, sf::Color> shipLook(const std::string& ship) {
            const auto path = engine::utility::dataPath("assets/ships/" + ship + ".json");
            try {
                const auto object = engine::utility::json::readObjectFile(path, "ship layout");
                const engine::utility::json::Reader reader(object, path.string());
                sf::Color tint = sf::Color::White;
                if (const auto color = reader.optional<std::vector<int>>("color"); color && color->size() >= 3) {
                    const auto channel = [&](const std::size_t i) { return static_cast<std::uint8_t>(std::clamp((*color)[i], 0, 255)); };
                    tint = sf::Color(channel(0), channel(1), channel(2), color->size() > 3 ? channel(3) : 255);
                }
                return {reader.get<std::string>("sprite", "JetFighter-Var3-Spritesheet"), tint};
            } catch (const std::exception& error) {
                engine::logging::writeOnce<engine::logging::Level::Warn>("pilot card ship " + ship, "{}", error.what());
                return {};
            }
        }
    }

    PilotLook pilotLook(const engine::utility::AssetManager& assets, const scripting::PilotInfo& pilot) {
        auto [sprite, tint] = shipLook(pilot.ship);
        if (!pilot.portrait.empty()) {
            sprite = pilot.portrait;
            tint = sf::Color::White;
        }
        PilotLook look{.image = std::nullopt, .tint = tint};
        if (const auto* found = assets.findSprite(sprite)) look.image = found->createInstance();
        return look;
    }

    ScenePilotSelect::ScenePilotSelect(Game& game, std::string name) : SceneBase(game, std::move(name)) {}

    ScenePilotSelect::Card ScenePilotSelect::makeCard(scripting::PilotInfo pilot) const {
        Card card;
        auto [image, tint] = pilotLook(game.getAssetManager(), pilot);
        card.image = std::move(image);
        card.tint = tint;
        // locked in the save file this run goes into (a run without one has every pilot)
        const auto* profile = game.getProfiles().get(game.getRunSetup().profile);
        card.locked = !saves::isAvailable(profile, saves::PilotKind, pilot.id, pilot.locked);

        const auto& ship = pilot.shipStats;
        const auto& run = pilot.stats;
        addStat(card.stats, ship.hull, "hull");
        addStat(card.stats, ship.speed, "speed");
        addStat(card.stats, ship.handling, "handling");
        addStat(card.stats, run.damage, "damage");
        addStat(card.stats, run.fireRate, "fire rate");
        addStat(card.stats, run.manaRecharge, "mana recharge");
        addStat(card.stats, run.scrapGain, "scrap gain");
        addStat(card.stats, ship.pickupRange, "pickup range");

        for (const auto& ability : pilot.abilities) {
            std::string line = ability.key ? std::format("[{}] {}", engine::utility::enumIdentifier(*ability.key), ability.name)
                                           : ability.name + " (no key)";
            if (ability.cooldown > 0.f) line += std::format(", {:g} s", ability.cooldown);
            card.abilities.push_back(std::move(line));
        }

        if (!pilot.turrets && !pilot.spells) {
            card.kit = "Standard kit";
        } else {
            const auto& catalog = game.getCatalog();
            const auto turrets = list(catalog, pilot.turrets.value_or(std::vector<std::string>{}), true);
            const auto spells = list(catalog, pilot.spells.value_or(std::vector<std::string>{}), false);
            card.kit = turrets.empty() && spells.empty() ? "Nothing"
                     : spells.empty()                    ? turrets
                     : turrets.empty()                   ? spells
                                                         : turrets + "; " + spells;
        }
        card.pilot = std::move(pilot);
        return card;
    }

    void ScenePilotSelect::init() {
        chosen.reset();
        backPressed = false;
        cards.clear();
        // what the save file has earned by now is unlocked before the cards say otherwise
        if (game.getProfiles().get(game.getRunSetup().profile)) {
            (void)scripting::checkUnlocks(game.getScripts().state(), game.getProfiles(), game.getRunSetup().profile);
        }
        for (auto& pilot : scripting::listPilots(game.getScripts().state())) cards.push_back(makeCard(std::move(pilot)));
    }

    void ScenePilotSelect::update(const float elapsedTime) {
        SceneBase::update(elapsedTime);
        if (chosen) {
            game.getRunSetup().pilot = *std::exchange(chosen, std::nullopt);
            game.getSceneManager().changeScene("main");
        } else if (std::exchange(backPressed, false)) {
            // back to the run slots the run was going into, if it was going into one
            game.getSceneManager().changeScene(game.getRunSetup().profile >= 0 ? "run_slots" : "main_menu");
        }
    }

    void ScenePilotSelect::drawUI(ui::Ui& ui) {
        std::vector<ui::PilotCardView> views;
        views.reserve(cards.size());
        for (const auto& card : cards) {
            views.push_back({.id = card.pilot.id,
                             .name = card.pilot.name,
                             .description = card.pilot.description,
                             .image = card.image ? &card.image->sprite : nullptr,
                             .tint = card.tint,
                             .stats = card.stats,
                             .abilities = card.abilities,
                             .kit = card.kit,
                             .locked = card.locked,
                             .lockedHint = card.pilot.locked});
        }
        const auto choice = ui.pilotSelect({.cards = views});
        if (!choice) return;
        if (choice->kind == ui::PilotSelectChoice::Kind::Fly) chosen = choice->pilot;
        else backPressed = true;
    }
}
