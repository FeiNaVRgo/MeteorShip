#ifndef METEORSHIP_SCENECOLLECTION_H
#define METEORSHIP_SCENECOLLECTION_H

#include <optional>
#include <string>
#include <vector>

#include <boost/signals2/connection.hpp>
#include <SFML/Graphics/Color.hpp>
#include <SFML/Graphics/Rect.hpp>

#include "engine/Graphics/AnimatedSprite.h"
#include "game/SceneLogic/Scenes/SceneBase.h"
#include "game/SceneLogic/Scenes/ScenePilotSelect.h"

namespace ms::inventory {
    class Spell;
    class Turret;
}

namespace ms::scene_logic::scenes {
    // A save file's collection (from its run slots): every pilot, turret and spell, on a
    // tab each. What the save file has unlocked shows by name, found (had in a run) or not
    // yet; what it hasn't shows as ??? with how to unlock it. Hovering a found spell or
    // turret shows its card, a pilot its description; an unlocked pilot's INFO opens its
    // whole file (portrait, ship, record, stats) over the list, until CLOSE or Escape.
    class SceneCollection : public SceneBase {
        enum class Tab { Pilots, Turrets, Spells };
        enum class State { Locked, Unlocked, Found };

        struct Entry {
            std::string name;
            std::string detail; // a pilot's description, or a locked one's hint
            State state = State::Locked;
            const sf::Sprite* icon = nullptr; // a spell's or turret's
            std::optional<engine::graphics::AnimatedSprite> image; // a pilot's ship
            sf::Color tint = sf::Color::White;
            const inventory::Spell* spell = nullptr;
            const inventory::Turret* turret = nullptr;
        };

        Tab tab = Tab::Spells;
        std::vector<Entry> pilots, turrets, spells;
        std::vector<PilotCard> pilotCards; // one for each of `pilots`, in the same order
        std::optional<std::size_t> info;   // the pilot whose file is open
        std::string title;
        bool backPressed = false;
        // Escape: closes the open file, else goes back (main.lua leaves this screen alone)
        boost::signals2::scoped_connection escape;

        [[nodiscard]] std::vector<Entry>& entries();

    public:
        SceneCollection(Game& game, std::string name);

        // reads the save file (running its unlock rules first) and the catalog again
        void init() override;
        void destroy() override;
        void update(float elapsedTime) override;
        void drawUI(ui::Ui& ui) override;
    };
}

#endif //METEORSHIP_SCENECOLLECTION_H
