#ifndef METEORSHIP_RUNCOUNTS_H
#define METEORSHIP_RUNCOUNTS_H

// What one run counts (saves/Stats.h says what there is), and who did what to the ship. The
// scene tells it what happened; its report and the save file's record read it.

#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <SFML/System/Vector2.hpp>

#include "engine/ECS/ECS.h"
#include "engine/ECS/Entity.h"
#include "game/Combat/CombatEvents.h"
#include "game/Saves/Stats.h"

namespace ms::run {
    // Adds up fractions and hands them out in whole pieces: what is left over waits for the
    // next time (counters and scrap are whole numbers).
    struct WholePieces {
        float left = 0.f;

        // the whole pieces there are now, with `amount` more
        [[nodiscard]] int add(float amount);
    };

    class RunCounts {
        saves::Counters counters; // this run's
        // what has been dealt, taken and flown but not counted yet
        WholePieces damageDealt;
        WholePieces damageTaken;
        WholePieces distance;
        std::optional<sf::Vector2f> lastPosition; // the ship's
        std::string lastHitBy;   // what last damaged the ship, as a cause (Stats.h)
        std::string destroyedBy; // what destroyed it; empty while it flies
        // enemies destroyed lately and what they were, for the shots still flying from them
        std::deque<std::pair<engine::ecs::Entity, std::string>> fallen;

    public:
        // ---- each counts for the run, and for its save file (nullptr: the run isn't saved) ----
        void add(saves::ProfileData* saveFile, std::string_view key, int amount = 1);
        // damage the ship dealt, or took (and from what)
        void damaged(saves::ProfileData* saveFile, engine::ecs::ECS& ecs, engine::ecs::Entity ship,
                     const combat::EntityDamaged& event);
        // where the ship is after this step
        void flewTo(saves::ProfileData* saveFile, sf::Vector2f position);

        // an enemy was destroyed: remembered a while, with its definition's id
        void enemyFell(engine::ecs::Entity enemy, std::string id);
        // what an entity is, as a cause of death: an enemy's id, a body's kind, "self", "unknown"
        [[nodiscard]] std::string causeOf(engine::ecs::ECS& ecs, engine::ecs::Entity ship, engine::ecs::Entity source) const;
        // the ship was destroyed, by `killer`
        void shipDestroyed(engine::ecs::ECS& ecs, engine::ecs::Entity ship, engine::ecs::Entity killer);
        // what destroyed it: what last hit it, when the killer couldn't be named
        [[nodiscard]] std::string lostTo() const;

        // the run's own, saved with it
        template<typename Self>
        [[nodiscard]] auto& getCounters(this Self& self) { return self.counters; }
    };
}

#endif //METEORSHIP_RUNCOUNTS_H
