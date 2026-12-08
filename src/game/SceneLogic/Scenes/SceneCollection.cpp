#include "game/SceneLogic/Scenes/SceneCollection.h"

#include <algorithm>
#include <format>
#include <tuple>
#include <utility>
#include <vector>

#include <SFML/Window/Event.hpp>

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
#include "game/UI/Ui.h"

namespace ms::scene_logic::scenes {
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
        info.reset();
        pilots.clear();
        pilotCards.clear();
        turrets.clear();
        spells.clear();
        escape = game.getEvents().subscribe<sf::Event::KeyPressed>([this](const sf::Event::KeyPressed& key) {
            if (key.code != sf::Keyboard::Key::Escape) return;
            if (info) info.reset();
            else backPressed = true;
        });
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
            pilotCards.push_back(makePilotCard(game, pilot, index));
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

    void SceneCollection::destroy() { escape.disconnect(); }

    void SceneCollection::update(const float elapsedTime) {
        SceneBase::update(elapsedTime);
        if (info && *info < pilotCards.size()) pilotCards[*info].animate(elapsedTime);
        if (std::exchange(backPressed, false)) game.getSceneManager().changeScene("run_slots");
    }

    void SceneCollection::drawUI(ui::Ui& ui) {
        using View = ui::CollectionEntryView;
        const auto unlocked = [](const std::vector<Entry>& list) {
            return std::ranges::count_if(list, [](const Entry& entry) { return entry.state != State::Locked; });
        };
        const auto& shown = entries();
        // the unlocked pilots' files, for their INFO and the one that is open
        std::vector<ui::PilotCardView> files;
        if (tab == Tab::Pilots) {
            files.reserve(pilotCards.size());
            for (const auto& card : pilotCards) files.push_back(card.view());
        }
        std::vector<View> rows;
        rows.reserve(shown.size());
        for (const auto& entry : shown) {
            const auto row = rows.size();
            rows.push_back({.name = entry.name,
                            .detail = entry.detail,
                            .state = entry.state == State::Locked     ? View::State::Locked
                                     : entry.state == State::Found    ? View::State::Found
                                                                      : View::State::Unlocked,
                            .icon = entry.icon ? entry.icon : entry.image ? &entry.image->sprite : nullptr,
                            .tint = entry.icon ? sf::Color::White : entry.tint,
                            .spell = entry.spell,
                            .turret = entry.turret,
                            .pilot = row < files.size() && entry.state != State::Locked ? &files[row] : nullptr});
        }
        const auto found = std::ranges::count_if(shown, [](const Entry& entry) { return entry.state == State::Found; });
        const auto choice = ui.collection({
            .title = title,
            .tabs = {std::format("PILOTS {}/{}", unlocked(pilots), pilots.size()),
                     std::format("TURRETS {}/{}", unlocked(turrets), turrets.size()),
                     std::format("SPELLS {}/{}", unlocked(spells), spells.size())},
            .tab = static_cast<int>(tab),
            .summary = std::format("{} of {} unlocked, {} found", unlocked(shown), shown.size(), found),
            .entries = rows,
            .info = info && *info < files.size() ? &files[*info] : nullptr,
        });
        if (!choice) return;
        using Kind = ui::CollectionChoice::Kind;
        switch (choice->kind) {
            case Kind::Back: backPressed = true; break;
            case Kind::Tab:
                tab = static_cast<Tab>(std::clamp(choice->tab, 0, 2));
                info.reset();
                break;
            case Kind::Info:
                if (tab == Tab::Pilots && choice->entry < pilotCards.size()) info = choice->entry;
                break;
            case Kind::CloseInfo: info.reset(); break;
        }
    }
}
