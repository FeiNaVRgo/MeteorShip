#include "game/SceneLogic/Scenes/ScenePilotSelect.h"

#include <algorithm>
#include <cctype>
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

        // what the ship file says, read without running its scripts
        struct ShipFile {
            std::string sprite;
            sf::Color tint = sf::Color::White;
            std::string name; // "name"; its id, prettified, without one
            float health = 0.f;
            float maxSpeed = 0.f;
            float turnRate = 0.f;
            std::size_t mounts = 0;
        };

        ShipFile readShipFile(const std::string& ship) {
            ShipFile file{.name = prettyId(ship)};
            const auto path = engine::utility::dataPath("assets/ships/" + ship + ".json");
            try {
                const auto object = engine::utility::json::readObjectFile(path, "ship layout");
                const engine::utility::json::Reader reader(object, path.string());
                if (const auto color = reader.optional<std::vector<int>>("color"); color && color->size() >= 3) {
                    const auto channel = [&](const std::size_t i) { return static_cast<std::uint8_t>(std::clamp((*color)[i], 0, 255)); };
                    file.tint = sf::Color(channel(0), channel(1), channel(2), color->size() > 3 ? channel(3) : 255);
                }
                file.sprite = reader.get<std::string>("sprite", "JetFighter-Var3-Spritesheet");
                file.name = reader.get<std::string>("name", file.name);
                file.health = reader.get("health", 0.f);
                file.maxSpeed = reader.get("max_speed", 0.f);
                file.turnRate = reader.get("turn_rate", 0.f);
                if (const auto* mounts = reader.find("turret_mounts"); mounts && mounts->is_array()) {
                    file.mounts = mounts->as_array().size();
                }
            } catch (const std::exception& error) {
                engine::logging::writeOnce<engine::logging::Level::Warn>("pilot card ship " + ship, "{}", error.what());
            }
            return file;
        }

        std::optional<engine::graphics::AnimatedSprite> instanceOf(const engine::utility::AssetManager& assets,
                                                                   const std::string& sprite) {
            if (sprite.empty()) return std::nullopt;
            if (const auto* found = assets.findSprite(sprite)) return found->createInstance();
            engine::logging::writeOnce<engine::logging::Level::Warn>("pilot sprite " + sprite, "Unknown sprite '{}' on the pilot screen",
                                                                      sprite);
            return std::nullopt;
        }

        int percentOf(const float value) { return static_cast<int>(std::lround((value - 1.f) * 100.f)); }
    }

    PilotLook pilotLook(const engine::utility::AssetManager& assets, const scripting::PilotInfo& pilot) {
        const auto ship = readShipFile(pilot.ship);
        const bool portrait = !pilot.portrait.empty();
        PilotLook look{.image = std::nullopt, .tint = portrait ? sf::Color::White : ship.tint};
        if (const auto* found = assets.findSprite(portrait ? pilot.portrait : ship.sprite)) look.image = found->createInstance();
        return look;
    }

    void PilotCard::animate(const float seconds) {
        if (portrait) portrait->update(seconds);
        if (ship) ship->update(seconds);
    }

    ui::PilotCardView PilotCard::view() const {
        return {.id = pilot.id,
                .name = pilot.name,
                .description = pilot.description,
                .portrait = portrait ? &portrait->sprite : nullptr,
                .ship = ship ? &ship->sprite : nullptr,
                .shipTint = shipTint,
                .shipName = shipName,
                .shipNumbers = shipNumbers,
                .stats = stats,
                .abilities = abilities,
                .kit = kit,
                .locked = locked,
                .lockedHint = pilot.locked};
    }

    PilotCard makePilotCard(Game& game, scripting::PilotInfo pilot, const int profile) {
        PilotCard card;
        const auto& assets = game.getAssetManager();
        const auto ship = readShipFile(pilot.ship);
        card.portrait = instanceOf(assets, pilot.portrait);
        card.ship = instanceOf(assets, ship.sprite);
        card.shipTint = ship.tint;
        card.shipName = ship.name;
        // a run without a save file has every pilot
        card.locked = !saves::isAvailable(game.getProfiles().get(profile), saves::PilotKind, pilot.id, pilot.locked);

        // the ship as this pilot flies it
        const auto& flies = pilot.shipStats;
        const auto whole = [](const float value) { return std::format("{}", std::lround(value)); };
        card.shipNumbers = {{"HULL", whole(ship.health * flies.hull)},
                            {"SPEED", whole(ship.maxSpeed * flies.speed)},
                            {"TURN", whole(ship.turnRate * flies.handling)},
                            {"MOUNTS", std::to_string(ship.mounts)}};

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
            if (!ability.key) detail += detail.empty() ? "no key" : ", no key";
            card.abilities.push_back({.key = ability.key ? std::string(engine::utility::enumIdentifier(*ability.key)) : std::string{},
                                      .name = ability.name,
                                      .detail = std::move(detail)});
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

    ScenePilotSelect::ScenePilotSelect(Game& game, std::string name) : SceneBase(game, std::move(name)) {}

    void ScenePilotSelect::init() {
        startPressed = false;
        backPressed = false;
        cards.clear();
        // what the save file has earned by now is unlocked before the cards say otherwise
        if (game.getProfiles().get(game.getRunSetup().profile)) {
            (void)scripting::checkUnlocks(game.getScripts().state(), game.getProfiles(), game.getRunSetup().profile);
        }
        // locked or not in the save file this run goes into
        for (auto& pilot : scripting::listPilots(game.getScripts().state())) {
            cards.push_back(makePilotCard(game, std::move(pilot), game.getRunSetup().profile));
        }

        // the pilot flown last, else the first one that may fly
        const auto& last = game.getRunSetup().pilot;
        const auto flown = std::ranges::find_if(cards, [&](const PilotCard& card) { return card.pilot.id == last; });
        const auto open = std::ranges::find_if(cards, [](const PilotCard& card) { return !card.locked; });
        selected = flown != cards.end() && !flown->locked ? static_cast<std::size_t>(flown - cards.begin())
                 : open != cards.end()                    ? static_cast<std::size_t>(open - cards.begin())
                                                          : 0;
    }

    void ScenePilotSelect::update(const float elapsedTime) {
        SceneBase::update(elapsedTime);
        // the portraits blink and the ships' engines run
        for (auto& card : cards) card.animate(elapsedTime);
        if (std::exchange(startPressed, false) && selected < cards.size() && !cards[selected].locked) {
            game.getRunSetup().pilot = cards[selected].pilot.id;
            game.getSceneManager().changeScene("main");
        } else if (std::exchange(backPressed, false)) {
            // back to the run slots the run was going into, if it was going into one
            game.getSceneManager().changeScene(game.getRunSetup().profile >= 0 ? "run_slots" : "main_menu");
        }
    }

    void ScenePilotSelect::drawUI(ui::Ui& ui) {
        std::vector<ui::PilotCardView> views;
        views.reserve(cards.size());
        for (const auto& card : cards) views.push_back(card.view());
        const auto choice = ui.pilotSelect({.cards = views, .selected = selected});
        if (!choice) return;
        switch (choice->kind) {
            case ui::PilotSelectChoice::Kind::Select:
                if (choice->card < cards.size()) selected = choice->card;
                break;
            case ui::PilotSelectChoice::Kind::Start: startPressed = true; break;
            case ui::PilotSelectChoice::Kind::Back: backPressed = true; break;
        }
    }
}
