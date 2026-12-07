#include "game/SceneLogic/Scenes/SceneSaveFiles.h"

#include <format>
#include <utility>

#include "engine/UI/Nk.h"
#include "engine/nuklear_config.h"
#include "game/Game.h"

namespace ms::scene_logic::scenes {
    namespace {
        const nk_color TitleColor = nk_rgb(235, 235, 240);
        const nk_color TextColor = nk_rgb(185, 190, 200);
        const nk_color FaintColor = nk_rgb(110, 115, 125);
        const nk_color WarnColor = nk_rgb(230, 110, 100);
    }

    std::string formatPlayTime(const float seconds) {
        const int minutes = static_cast<int>(seconds / 60.f);
        return minutes >= 60 ? std::format("{}h {:02}m", minutes / 60, minutes % 60) : std::format("{}m", minutes);
    }

    SceneSaveFiles::SceneSaveFiles(Game& game, std::string name) : SceneBase(game, std::move(name)) {}

    void SceneSaveFiles::init() {
        opened.reset();
        created.reset();
        erased.reset();
        confirming.reset();
        backPressed = false;
        game.getProfiles().load();
    }

    void SceneSaveFiles::update(const float elapsedTime) {
        SceneBase::update(elapsedTime);
        auto& profiles = game.getProfiles();
        if (const auto index = std::exchange(erased, std::nullopt)) profiles.erase(*index);
        if (const auto index = std::exchange(created, std::nullopt)) {
            profiles.create(*index);
            opened = index;
        }
        if (const auto index = std::exchange(opened, std::nullopt)) {
            profiles.select(*index);
            game.getSceneManager().changeScene("run_slots");
        } else if (std::exchange(backPressed, false)) {
            game.getSceneManager().changeScene("main_menu");
        }
    }

    void SceneSaveFiles::drawUI(nk_context* ctx) {
        const auto window = game.getMainWindow().getSize();
        const auto skin = menuButtonSkin();
        const auto& profiles = game.getProfiles();
        const engine::ui::Panel<engine::ui::place::Center> panel{
            .name = "SaveFiles", .size = {560.f, 470.f}, .style = engine::ui::PanelStyle::dialog()};
        panel.draw(ctx, window, [&] {
            nk_layout_row_dynamic(ctx, 36.f, 1);
            nk_label_colored(ctx, "SAVE FILES", NK_TEXT_CENTERED, TitleColor);
            for (int index = 0; index < saves::ProfileCount; ++index) {
                const auto& profile = profiles.at(index);
                const bool asking = profile && confirming == index;
                int runs = 0;
                if (profile) {
                    for (const auto& slot : profile->slots) runs += slot ? 1 : 0;
                }
                engine::ui::weightedRow(ctx, 22.f, {0.08f, 0.62f, 0.3f},
                    [&] { nk_label_colored(ctx, std::format("{}", index + 1).c_str(), NK_TEXT_LEFT, FaintColor); },
                    [&] {
                        if (asking) {
                            nk_label_colored(ctx, std::format("Delete {} and its runs?", profile->name).c_str(),
                                             NK_TEXT_LEFT, WarnColor);
                        } else {
                            nk_label_colored(ctx, profile ? profile->name.c_str() : "Empty", NK_TEXT_LEFT,
                                             profile ? TitleColor : FaintColor);
                        }
                    },
                    [&] {
                        const auto inUse = profile ? std::format("{} of {} runs", runs, saves::SlotCount) : std::string();
                        nk_label_colored(ctx, inUse.c_str(), NK_TEXT_RIGHT, FaintColor);
                    });
                if (!profile) {
                    engine::ui::weightedRow(ctx, 34.f, {0.08f, 0.62f, 0.3f},
                        [&] { nk_spacing(ctx, 1); },
                        [&] { nk_label_colored(ctx, "Start a new save file here.", NK_TEXT_LEFT, FaintColor); },
                        [&] { if (engine::ui::button(ctx, "NEW", &skin)) created = index; });
                    continue;
                }
                const auto details = std::format("Best {}  |  {} played", profile->bestScore, formatPlayTime(profile->playTime));
                engine::ui::weightedRow(ctx, 34.f, {0.08f, 0.52f, 0.2f, 0.2f},
                    [&] { nk_spacing(ctx, 1); },
                    [&] { nk_label_colored(ctx, details.c_str(), NK_TEXT_LEFT, TextColor); },
                    [&] {
                        if (asking) {
                            if (engine::ui::button(ctx, "YES", &skin)) erased = index;
                        } else if (engine::ui::button(ctx, "OPEN", &skin)) {
                            opened = index;
                        }
                    },
                    [&] {
                        if (asking) {
                            if (engine::ui::button(ctx, "NO", &skin)) confirming.reset();
                        } else if (engine::ui::button(ctx, "DELETE", &skin)) {
                            confirming = index;
                        }
                    });
            }
            engine::ui::spacer(ctx, 8.f);
            engine::ui::weightedRow(ctx, 40.f, {0.35f, 0.3f, 0.35f},
                [&] { nk_spacing(ctx, 1); },
                [&] { if (engine::ui::button(ctx, "BACK", &skin)) backPressed = true; },
                [&] { nk_spacing(ctx, 1); });
        });
    }
}
