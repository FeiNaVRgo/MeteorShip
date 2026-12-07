#include "game/SceneLogic/Scenes/SceneCollection.h"

#include <algorithm>
#include <format>
#include <tuple>
#include <utility>

#include "engine/UI/Nk.h"
#include "engine/nuklear_config.h"
#include "game/Game.h"
#include "game/Inventory/ItemInfo.h"
#include "game/Inventory/Spell.h"
#include "game/Inventory/Turret.h"
#include "game/SceneLogic/Catalog.h"
#include "game/SceneLogic/Saves/Profiles.h"
#include "game/SceneLogic/Saves/Unlocks.h"
#include "game/SceneLogic/Scenes/ScenePilotSelect.h"
#include "game/Scripting/Pilots.h"
#include "game/Scripting/Unlocks.h"
#include "game/UI/ItemCard.h"

namespace ms::scene_logic::scenes {
    namespace {
        constexpr float RowHeight = 36.f;
        const nk_color TitleColor = nk_rgb(235, 235, 240);
        const nk_color TextColor = nk_rgb(185, 190, 200);
        const nk_color FaintColor = nk_rgb(110, 115, 125);
        const nk_color FoundColor = nk_rgb(110, 220, 120);
        const nk_color LockedColor = nk_rgb(230, 180, 90);
    }

    SceneCollection::SceneCollection(Game& game, std::string name) : SceneBase(game, std::move(name)) {}

    std::vector<SceneCollection::Entry>& SceneCollection::entries() {
        switch (tab) {
            case Tab::Pilots: return pilots;
            case Tab::Turrets: return turrets;
            case Tab::Spells: break;
        }
        return spells;
    }

    void SceneCollection::init() {
        backPressed = false;
        pilots.clear();
        turrets.clear();
        spells.clear();
        auto& profiles = game.getProfiles();
        const int index = profiles.selected() >= 0 ? profiles.selected() : game.getRunSetup().profile;
        // what has been earned by now is unlocked before the list says otherwise
        if (profiles.get(index)) (void)scripting::checkUnlocks(game.getScripts().state(), profiles, index);
        const auto* profile = profiles.get(index);
        title = profile ? "COLLECTION  -  " + profile->name : "COLLECTION";

        const auto stateOf = [&](const std::string_view kind, const std::string& id, const std::string_view hint) {
            if (!saves::isAvailable(profile, kind, id, hint)) return State::Locked;
            return profile && saves::hasFound(*profile, kind, id) ? State::Found : State::Unlocked;
        };

        for (const auto& pilot : scripting::listPilots(game.getScripts().state())) {
            auto [image, tint] = pilotLook(game.getAssetManager(), pilot);
            const auto state = stateOf(saves::PilotKind, pilot.id, pilot.locked);
            pilots.push_back({.name = pilot.name,
                              .detail = state == State::Locked ? pilot.locked : pilot.description,
                              .state = state,
                              .icon = nullptr,
                              .image = std::move(image),
                              .tint = tint});
        }
        const auto& catalog = game.getCatalog();
        for (const auto& id : catalog.getPlayerTurrets()) {
            const auto* turret = catalog.findTurret(id);
            if (!turret) continue;
            const auto hint = catalog.lockedHint(LootDrop::Kind::Turret, id);
            const auto state = stateOf(saves::TurretKind, id, hint);
            turrets.push_back({.name = turret->getName(), .detail = std::string(hint), .state = state,
                               .icon = turret->getIcon(), .turret = turret});
        }
        for (const auto& id : catalog.getPlayerSpells()) {
            const auto* spell = catalog.findSpell(id);
            if (!spell) continue;
            const auto hint = catalog.lockedHint(LootDrop::Kind::Spell, id);
            const auto state = stateOf(saves::SpellKind, id, hint);
            spells.push_back({.name = spell->getName(), .detail = std::string(hint), .state = state,
                              .icon = spell->getIcon(), .spell = spell});
        }
    }

    void SceneCollection::update(const float elapsedTime) {
        SceneBase::update(elapsedTime);
        if (std::exchange(backPressed, false)) game.getSceneManager().changeScene("run_slots");
    }

    void SceneCollection::drawRows(nk_context* ctx, const Entry*& hovered, sf::FloatRect& hoveredRow) {
        for (const auto& entry : entries()) {
            const bool locked = entry.state == State::Locked;
            nk_layout_row_template_begin(ctx, RowHeight);
            nk_layout_row_template_push_static(ctx, RowHeight);
            nk_layout_row_template_push_dynamic(ctx);
            nk_layout_row_template_push_static(ctx, 240.f);
            nk_layout_row_template_end(ctx);

            const auto first = nk_widget_bounds(ctx);
            bool overRow = nk_widget_is_hovered(ctx);
            if (locked) {
                nk_label_colored(ctx, "?", NK_TEXT_CENTERED, FaintColor);
            } else if (entry.icon) {
                nk_image(ctx, engine::ui::subImage(*entry.icon));
            } else if (entry.image) {
                nk_image_color(ctx, engine::ui::subImage(entry.image->sprite),
                               nk_rgba(entry.tint.r, entry.tint.g, entry.tint.b, entry.tint.a));
            } else {
                nk_spacing(ctx, 1);
            }
            overRow = overRow || nk_widget_is_hovered(ctx);
            nk_label_colored(ctx, locked ? "???" : entry.name.c_str(), NK_TEXT_LEFT,
                             locked ? FaintColor : entry.state == State::Found ? TitleColor : TextColor);
            overRow = overRow || nk_widget_is_hovered(ctx);
            const auto last = nk_widget_bounds(ctx);
            if (locked) {
                nk_label_colored(ctx, "locked", NK_TEXT_RIGHT, LockedColor);
            } else if (entry.state == State::Found) {
                nk_label_colored(ctx, "found", NK_TEXT_RIGHT, FoundColor);
            } else {
                nk_label_colored(ctx, "not found yet", NK_TEXT_RIGHT, FaintColor);
            }
            if (!overRow) continue;
            // how to unlock it, or what a pilot is like, as a tooltip; a spell's or turret's card after the panel
            if (locked || (!entry.spell && !entry.turret)) {
                if (!entry.detail.empty()) {
                    nk_tooltip(ctx, (locked ? "To unlock: " + entry.detail : entry.detail).c_str());
                }
            } else {
                hovered = &entry;
                hoveredRow = sf::FloatRect({first.x, first.y}, {last.x + last.w - first.x, first.h});
            }
        }
    }

    void SceneCollection::drawUI(nk_context* ctx) {
        const auto window = game.getMainWindow().getSize();
        const auto skin = menuButtonSkin();
        const sf::Vector2f size{620.f, std::min(620.f, static_cast<float>(window.y) - 32.f)};
        const engine::ui::Panel<engine::ui::place::Center> panel{.name = "Collection", .size = size,
                                                                 .style = engine::ui::PanelStyle::dialog()};
        const Entry* hovered = nullptr;
        sf::FloatRect hoveredRow;
        panel.draw(ctx, window, [&] {
            nk_layout_row_dynamic(ctx, 30.f, 1);
            nk_label_colored(ctx, title.c_str(), NK_TEXT_CENTERED, TitleColor);

            // the tabs: how much of each is unlocked; the open one as a label
            const auto count = [](const std::vector<Entry>& list) {
                return std::ranges::count_if(list, [](const Entry& entry) { return entry.state != State::Locked; });
            };
            nk_layout_row_dynamic(ctx, 34.f, 3);
            for (const auto [which, label, list] : {std::tuple{Tab::Pilots, "PILOTS", &pilots},
                                                    std::tuple{Tab::Turrets, "TURRETS", &turrets},
                                                    std::tuple{Tab::Spells, "SPELLS", &spells}}) {
                const auto text = std::format("{} {}/{}", label, count(*list), list->size());
                if (which == tab) {
                    nk_label_colored(ctx, text.c_str(), NK_TEXT_CENTERED, TitleColor);
                } else if (engine::ui::button(ctx, text.c_str(), &skin)) {
                    tab = which;
                }
            }
            const auto& shown = entries();
            const auto found = std::ranges::count_if(shown, [](const Entry& entry) { return entry.state == State::Found; });
            nk_layout_row_dynamic(ctx, 20.f, 1);
            nk_label_colored(ctx, std::format("{} of {} unlocked, {} found", count(shown), shown.size(), found).c_str(),
                             NK_TEXT_CENTERED, TextColor);

            // the list scrolls; the tabs and BACK stay put
            nk_layout_row_dynamic(ctx, size.y - 165.f, 1);
            if (nk_group_begin(ctx, "CollectionList", NK_WINDOW_BORDER)) {
                drawRows(ctx, hovered, hoveredRow);
                nk_group_end(ctx);
            }
            engine::ui::weightedRow(ctx, 40.f, {0.35f, 0.3f, 0.35f},
                [&] { nk_spacing(ctx, 1); },
                [&] { if (engine::ui::button(ctx, "BACK", &skin)) backPressed = true; },
                [&] { nk_spacing(ctx, 1); });
        });
        if (!hovered) return;
        const auto info = hovered->spell ? inventory::describe(*hovered->spell) : inventory::describe(*hovered->turret);
        ui::drawItemCard(ctx, window, hoveredRow, {.info = info, .icon = hovered->icon, .turret = hovered->turret},
                         {.windowName = "CollectionCard", .inFront = true});
    }
}
