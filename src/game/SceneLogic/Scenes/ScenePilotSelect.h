#ifndef METEORSHIP_SCENEPILOTSELECT_H
#define METEORSHIP_SCENEPILOTSELECT_H

#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <SFML/Graphics/Color.hpp>

#include "engine/Graphics/AnimatedSprite.h"
#include "game/SceneLogic/Scenes/SceneBase.h"
#include "game/Scripting/Pilots.h"
#include "game/UI/UiViews.h"

namespace ms::engine::utility {
    class AssetManager;
}

namespace ms::scene_logic::scenes {
    // how a pilot looks on a card: its portrait, else its ship's sprite in the ship's colour
    struct PilotLook {
        std::optional<engine::graphics::AnimatedSprite> image;
        sf::Color tint = sf::Color::White;
    };
    [[nodiscard]] PilotLook pilotLook(const engine::utility::AssetManager& assets, const scripting::PilotInfo& pilot);

    // Everything the pilot screens show about one pilot: its portrait, its ship as this
    // pilot flies it, what it changes, its abilities and its kit. The pilot select screen
    // and the collection's INFO both show it.
    struct PilotCard {
        scripting::PilotInfo pilot;
        std::optional<engine::graphics::AnimatedSprite> portrait; // "portrait"; none without one
        std::optional<engine::graphics::AnimatedSprite> ship;
        sf::Color shipTint = sf::Color::White;
        std::string shipName;
        std::vector<ui::ShipNumberView> shipNumbers;
        std::vector<ui::PilotStatView> stats;
        std::vector<ui::PilotAbilityView> abilities;
        std::string kit;
        bool locked = false; // not unlocked in the save file it was made for

        // the portrait blinks and the ship's engine runs, `seconds` on
        void animate(float seconds);
        // what Ui is handed; it points into this card
        [[nodiscard]] ui::PilotCardView view() const;
    };
    // That pilot's card, locked or not in save file `profile` (-1: none, all unlocked).
    [[nodiscard]] PilotCard makePilotCard(Game& game, scripting::PilotInfo pilot, int profile);

    // Before a run: every pilot (pilots.define) in a list; the selected one's portrait,
    // ship, record (description, abilities, kit) and stats beside it. START flies the run
    // with that pilot (RunSetup); a pilot the run's save file hasn't unlocked shows how to
    // unlock it instead.
    class ScenePilotSelect : public SceneBase {
        std::vector<PilotCard> cards;
        std::size_t selected = 0;
        // pressed in drawUI, carried out in the next update (never while the UI draws)
        bool startPressed = false;
        bool backPressed = false;

    public:
        ScenePilotSelect(Game& game, std::string name);

        // reads the pilots again, so F5 and new scripts show up
        void init() override;
        void update(float elapsedTime) override;
        void drawUI(ui::Ui& ui) override;
    };
}

#endif //METEORSHIP_SCENEPILOTSELECT_H
