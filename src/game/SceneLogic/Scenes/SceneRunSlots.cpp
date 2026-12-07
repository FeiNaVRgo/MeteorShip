#include "game/SceneLogic/Scenes/SceneRunSlots.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <utility>

#include "engine/UI/Nk.h"
#include "engine/nuklear_config.h"
#include "game/Game.h"
#include "game/SceneLogic/Scenes/SceneSaveFiles.h"
#include "game/UI/GameHud.h"

namespace ms::scene_logic::scenes {
    namespace {
        const nk_color TitleColor = nk_rgb(235, 235, 240);
        const nk_color TextColor = nk_rgb(185, 190, 200);
        const nk_color FaintColor = nk_rgb(110, 115, 125);
        const nk_color WarnColor = nk_rgb(230, 110, 100);
    }

    SceneRunSlots::SceneRunSlots(Game& game, std::string name) : SceneBase(game, std::move(name)) {}

    void SceneRunSlots::init() {
        started.reset();
        continued.reset();
        abandoned.reset();
        confirming.reset();
        renamed = backPressed = collectionPressed = false;
        auto& profiles = game.getProfiles();
        // nothing chosen on the list: the save file the last run was in, if any
        if (profiles.selected() < 0) profiles.select(game.getRunSetup().profile);
        const auto* profile = profiles.get(profiles.selected());
        const std::string name = profile ? profile->name : std::string();
        nameLength = static_cast<int>(std::min(name.size(), nameBuffer.size() - 1));
        std::memcpy(nameBuffer.data(), name.data(), static_cast<std::size_t>(nameLength));
    }

    void SceneRunSlots::update(const float elapsedTime) {
        SceneBase::update(elapsedTime);
        auto& profiles = game.getProfiles();
        const int index = profiles.selected();
        auto* profile = profiles.get(index);
        auto& scenes = game.getSceneManager();
        // nothing opened (or it went away): back to the list
        if (!profile || std::exchange(backPressed, false)) {
            scenes.changeScene("save_files");
            return;
        }
        if (std::exchange(collectionPressed, false)) {
            scenes.changeScene("collection");
            return;
        }
        if (std::exchange(renamed, false)) {
            std::string name(nameBuffer.data(), static_cast<std::size_t>(nameLength));
            if (!name.empty() && name != profile->name) {
                profile->name = std::move(name);
                (void)profiles.save(index);
            }
        }
        if (const auto slot = std::exchange(abandoned, std::nullopt)) {
            profiles.eraseRun(index, *slot);
            confirming.reset();
        }
        auto& setup = game.getRunSetup();
        if (const auto slot = std::exchange(started, std::nullopt)) {
            setup = {.pilot = setup.pilot, .profile = index, .slot = *slot, .resume = false};
            scenes.changeScene("pilot_select");
        } else if (const auto slot = std::exchange(continued, std::nullopt)) {
            const auto& summary = profile->slots[static_cast<std::size_t>(*slot)];
            setup = {.pilot = summary ? summary->pilot : setup.pilot, .profile = index, .slot = *slot, .resume = true};
            scenes.changeScene("main");
        }
    }

    void SceneRunSlots::drawUI(nk_context* ctx) {
        const auto window = game.getMainWindow().getSize();
        const auto skin = menuButtonSkin();
        const auto* profile = game.getProfiles().get(game.getProfiles().selected());
        if (!profile) return;
        const engine::ui::Panel<engine::ui::place::Center> panel{
            .name = "RunSlots", .size = {560.f, 420.f}, .style = engine::ui::PanelStyle::dialog()};
        panel.draw(ctx, window, [&] {
            engine::ui::weightedRow(ctx, 32.f, {0.62f, 0.38f},
                [&] {
                    nk_edit_string(ctx, NK_EDIT_FIELD, nameBuffer.data(), &nameLength, static_cast<int>(nameBuffer.size()) - 1,
                                   nk_filter_default);
                },
                [&] { if (engine::ui::button(ctx, "RENAME", &skin)) renamed = true; });
            nk_layout_row_dynamic(ctx, 20.f, 1);
            nk_label_colored(ctx,
                             std::format("Best score {}  |  best wave {}  |  {} started, {} lost  |  {} played", profile->bestScore,
                                         profile->bestWave, profile->runsStarted, profile->runsLost,
                                         formatPlayTime(profile->playTime))
                                 .c_str(),
                             NK_TEXT_LEFT, TextColor);
            engine::ui::spacer(ctx, 6.f);

            for (int slot = 0; slot < saves::SlotCount; ++slot) {
                const auto& summary = profile->slots[static_cast<std::size_t>(slot)];
                const bool asking = summary && confirming == slot;
                engine::ui::weightedRow(ctx, 22.f, {0.6f, 0.4f},
                    [&] {
                        if (!summary) {
                            nk_label_colored(ctx, std::format("SLOT {}  -  empty", slot + 1).c_str(), NK_TEXT_LEFT, FaintColor);
                        } else if (asking) {
                            nk_label_colored(ctx, std::format("SLOT {}  -  abandon this run for good?", slot + 1).c_str(),
                                             NK_TEXT_LEFT, WarnColor);
                        } else {
                            nk_label_colored(ctx, std::format("SLOT {}  -  {}", slot + 1, summary->pilotName).c_str(),
                                             NK_TEXT_LEFT, TitleColor);
                        }
                    },
                    [&] {
                        const auto saved = summary ? "saved " + summary->savedAt : std::string();
                        nk_label_colored(ctx, saved.c_str(), NK_TEXT_RIGHT, FaintColor);
                    });
                if (!summary) {
                    engine::ui::weightedRow(ctx, 36.f, {0.7f, 0.3f},
                        [&] { nk_spacing(ctx, 1); },
                        [&] { if (engine::ui::button(ctx, "NEW RUN", &skin)) started = slot; });
                } else {
                    const auto details = std::format("Wave {}, score {}, {}", summary->wave, summary->score,
                                                     ui::formatTime(summary->time));
                    engine::ui::weightedRow(ctx, 36.f, {0.5f, 0.25f, 0.25f},
                        [&] { nk_label_colored(ctx, details.c_str(), NK_TEXT_LEFT, TextColor); },
                        [&] {
                            if (asking) {
                                if (engine::ui::button(ctx, "YES", &skin)) abandoned = slot;
                            } else if (engine::ui::button(ctx, "CONTINUE", &skin)) {
                                continued = slot;
                            }
                        },
                        [&] {
                            if (asking) {
                                if (engine::ui::button(ctx, "NO", &skin)) confirming.reset();
                            } else if (engine::ui::button(ctx, "ABANDON", &skin)) {
                                confirming = slot;
                            }
                        });
                }
                engine::ui::spacer(ctx, 6.f);
            }
            engine::ui::weightedRow(ctx, 40.f, {0.15f, 0.33f, 0.04f, 0.33f, 0.15f},
                [&] { nk_spacing(ctx, 1); },
                [&] { if (engine::ui::button(ctx, "COLLECTION", &skin)) collectionPressed = true; },
                [&] { nk_spacing(ctx, 1); },
                [&] { if (engine::ui::button(ctx, "BACK", &skin)) backPressed = true; },
                [&] { nk_spacing(ctx, 1); });
        });
    }
}
