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

    // Before a run: a card for every pilot (pilots.define) with its ship, what its stats
    // change, its abilities and its kit. FLY starts the run with that pilot (RunSetup); a
    // pilot the run's save file hasn't unlocked shows how to unlock it instead.
    class ScenePilotSelect : public SceneBase {
        struct Card {
            scripting::PilotInfo pilot;
            // the portrait, else the ship's sprite, as the ship would look
            std::optional<engine::graphics::AnimatedSprite> image;
            sf::Color tint = sf::Color::White;
            std::vector<std::pair<std::string, bool>> stats; // "+25% speed", and whether that is better
            std::vector<std::string> abilities;              // "[LShift] Overdrive, 12 s"
            std::string kit;
            bool locked = false; // not unlocked in the run's save file: no FLY, its hint instead
        };

        std::vector<Card> cards;
        // pressed in drawUI, carried out in the next update (never while Nuklear draws)
        std::optional<std::string> chosen;
        bool backPressed = false;

        [[nodiscard]] Card makeCard(scripting::PilotInfo pilot) const;
        void drawCard(nk_context* ctx, const Card& card, const nk_style_button& skin);

    public:
        ScenePilotSelect(Game& game, std::string name);

        // reads the pilots again, so F5 and new scripts show up
        void init() override;
        void update(float elapsedTime) override;
        void drawUI(nk_context* ctx) override;
    };
}

#endif //METEORSHIP_SCENEPILOTSELECT_H
