#include "game/SceneLogic/Scenes/ScenePilotSelect.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <exception>
#include <format>
#include <utility>

#include "engine/UI/Nk.h"
#include "engine/Utility/DataPath.h"
#include "engine/Utility/Json.h"
#include "engine/Utility/Log.h"
#include "engine/Utility/Reflection.h"
#include "engine/nuklear_config.h"
#include "game/Game.h"
#include "game/SceneLogic/Catalog.h"
#include "game/SceneLogic/Saves/Profiles.h"
#include "game/SceneLogic/Saves/Unlocks.h"
#include "game/Scripting/Unlocks.h"

namespace ms::scene_logic::scenes {
    namespace {
        constexpr float CardWidth = 250.f;
        constexpr float CardHeight = 470.f;
        constexpr float RowHeight = 18.f;
        const nk_color TitleColor = nk_rgb(235, 235, 240);
        const nk_color TextColor = nk_rgb(185, 190, 200);
        const nk_color HeadingColor = nk_rgb(120, 150, 200);
        const nk_color BetterColor = nk_rgb(110, 220, 120);
        const nk_color WorseColor = nk_rgb(230, 110, 100);
        const nk_color LockedColor = nk_rgb(230, 180, 90);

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

    void ScenePilotSelect::drawCard(nk_context* ctx, const Card& card, const nk_style_button& skin) {
        const auto& pilot = card.pilot;
        if (!nk_group_begin(ctx, pilot.id.c_str(), NK_WINDOW_BORDER)) return;
        const auto heading = [&](const char* text) {
            nk_layout_row_dynamic(ctx, RowHeight, 1);
            nk_label_colored(ctx, text, NK_TEXT_LEFT, HeadingColor);
        };
        const auto line = [&](const std::string& text, const nk_color color = TextColor) {
            nk_layout_row_dynamic(ctx, RowHeight, 1);
            nk_label_colored(ctx, text.c_str(), NK_TEXT_LEFT, color);
        };

        nk_layout_row_dynamic(ctx, 24.f, 1);
        nk_label_colored(ctx, pilot.name.c_str(), NK_TEXT_CENTERED, TitleColor);
        if (card.image) {
            engine::ui::weightedRow(ctx, 64.f, {0.36f, 0.28f, 0.36f},
                [&] { nk_spacing(ctx, 1); },
                [&] {
                    // a locked pilot's ship is a dark shape
                    nk_image_color(ctx, engine::ui::subImage(card.image->sprite),
                                   card.locked ? nk_rgba(40, 40, 48, 255) : nk_rgba(card.tint.r, card.tint.g, card.tint.b, card.tint.a));
                },
                [&] { nk_spacing(ctx, 1); });
        }
        if (!pilot.description.empty()) {
            nk_layout_row_dynamic(ctx, 3.f * RowHeight, 1);
            nk_label_colored_wrap(ctx, pilot.description.c_str(), TextColor);
        }

        heading("STATS");
        if (card.stats.empty()) line("Even all round");
        for (const auto& [text, better] : card.stats) line(text, better ? BetterColor : WorseColor);
        heading("ABILITIES");
        if (card.abilities.empty()) line("None");
        for (const auto& ability : card.abilities) line(ability);
        heading("KIT");
        nk_layout_row_dynamic(ctx, 2.f * RowHeight, 1);
        nk_label_colored_wrap(ctx, card.kit.c_str(), TextColor);

        nk_layout_row_dynamic(ctx, 36.f, 1);
        if (card.locked) {
            // what it takes, in place of the button
            nk_label_colored_wrap(ctx, ("LOCKED: " + pilot.locked).c_str(), LockedColor);
        } else if (engine::ui::button(ctx, "FLY", &skin)) {
            chosen = pilot.id;
        }
        nk_group_end(ctx);
    }

    void ScenePilotSelect::drawUI(nk_context* ctx) {
        const auto window = game.getMainWindow().getSize();
        const auto skin = menuButtonSkin();
        const float available = std::max(CardWidth, static_cast<float>(window.x) - 32.f);
        const std::size_t perRow = std::clamp<std::size_t>(static_cast<std::size_t>(available / (CardWidth + 8.f)), 1,
                                                           std::max<std::size_t>(cards.size(), 1));
        const std::size_t rows = cards.empty() ? 1 : (cards.size() + perRow - 1) / perRow;
        const sf::Vector2f wanted{static_cast<float>(perRow) * (CardWidth + 8.f) + 24.f,
                                  110.f + static_cast<float>(rows) * (CardHeight + 8.f)};
        const sf::Vector2f size{std::min(wanted.x, static_cast<float>(window.x) - 16.f),
                                std::min(wanted.y, static_cast<float>(window.y) - 16.f)};

        // scrolls when the cards don't fit the window
        engine::ui::PanelStyle style = engine::ui::PanelStyle::dialog();
        style.flags = NK_WINDOW_BORDER;
        const engine::ui::Panel<engine::ui::place::Center> panel{.name = "PilotSelect", .size = size, .style = style};
        panel.draw(ctx, window, [&] {
            nk_layout_row_dynamic(ctx, 32.f, 1);
            nk_label_colored(ctx, "CHOOSE YOUR PILOT", NK_TEXT_CENTERED, TitleColor);
            if (cards.empty()) {
                nk_layout_row_dynamic(ctx, 40.f, 1);
                nk_label_colored(ctx, "No pilots are defined (scripts/lua/pilots).", NK_TEXT_CENTERED, WorseColor);
            }
            for (std::size_t first = 0; first < cards.size(); first += perRow) {
                nk_layout_row_dynamic(ctx, CardHeight, static_cast<int>(perRow));
                for (std::size_t index = first; index < std::min(first + perRow, cards.size()); ++index) {
                    drawCard(ctx, cards[index], skin);
                }
            }
            engine::ui::weightedRow(ctx, 40.f, {0.35f, 0.3f, 0.35f},
                [&] { nk_spacing(ctx, 1); },
                [&] { if (engine::ui::button(ctx, "BACK", &skin)) backPressed = true; },
                [&] { nk_spacing(ctx, 1); });
        });
    }
}
