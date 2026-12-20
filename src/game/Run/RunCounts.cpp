#include "game/Run/RunCounts.h"

#include <algorithm>

#include "engine/ECS/Body.h"
#include "game/Combat/Health.h"
#include "game/Enemies/Enemy.h"

namespace ms::run {
    int WholePieces::add(const float amount) {
        left += amount;
        const int whole = static_cast<int>(left);
        left -= static_cast<float>(whole);
        return whole;
    }

    void RunCounts::add(saves::ProfileData* saveFile, const std::string_view key, const int amount) {
        saves::addCounter(counters, key, amount);
        if (saveFile) saves::addCounter(saveFile->counters, key, amount);
    }

    void RunCounts::damaged(saves::ProfileData* saveFile, engine::ecs::ECS& ecs, const engine::ecs::Entity ship,
                            const combat::EntityDamaged& event) {
        // a hit counts at most the target's whole health, so a script's ecs:damage(e, 1e9)
        // isn't a billion (the target is still there: its removal comes after this event)
        constexpr float MostPerHit = 1e6f;
        float amount = std::clamp(event.amount, 0.f, MostPerHit);
        if (const auto* health = ecs.tryGetComponent<combat::Health>(event.entity)) {
            amount = std::min(amount, health->max);
        }
        if (event.entity == ship) {
            lastHitBy = causeOf(ecs, ship, event.source);
            add(saveFile, saves::counter::DamageTaken, damageTaken.add(amount));
        } else if (event.source == ship) {
            add(saveFile, saves::counter::DamageDealt, damageDealt.add(amount));
        }
    }

    void RunCounts::flewTo(saves::ProfileData* saveFile, const sf::Vector2f position) {
        if (lastPosition) {
            // a jump (an ability's blink, a run carried on) isn't flying
            constexpr float MostPerStep = 200.f;
            const float moved = (position - *lastPosition).length();
            if (moved < MostPerStep) add(saveFile, saves::counter::Distance, distance.add(moved));
        }
        lastPosition = position;
    }

    void RunCounts::enemyFell(const engine::ecs::Entity enemy, std::string id) {
        constexpr std::size_t Remembered = 64;
        fallen.emplace_back(enemy, std::move(id));
        if (fallen.size() > Remembered) fallen.pop_front();
    }

    std::string RunCounts::causeOf(engine::ecs::ECS& ecs, const engine::ecs::Entity ship,
                                   const engine::ecs::Entity source) const {
        if (source == engine::ecs::NullEntity) return std::string(saves::UnknownCause);
        if (!ecs.isEntityAlive(source)) {
            // destroyed by now: what it was, if it was an enemy destroyed lately
            const auto found = std::ranges::find(fallen, source, &std::pair<engine::ecs::Entity, std::string>::first);
            return found != fallen.end() ? found->second : std::string(saves::UnknownCause);
        }
        if (source == ship) return std::string(saves::SelfCause);
        if (const auto* enemy = ecs.tryGetComponent<enemies::Enemy>(source)) return enemy->definitionId;
        if (const auto* body = ecs.tryGetComponent<engine::ecs::Body>(source)) return body->kind;
        return std::string(saves::UnknownCause);
    }

    void RunCounts::shipDestroyed(engine::ecs::ECS& ecs, const engine::ecs::Entity ship, const engine::ecs::Entity killer) {
        destroyedBy = causeOf(ecs, ship, killer);
        if (destroyedBy == saves::UnknownCause && !lastHitBy.empty()) destroyedBy = lastHitBy;
    }

    std::string RunCounts::lostTo() const {
        if (!destroyedBy.empty()) return destroyedBy;
        return lastHitBy.empty() ? std::string(saves::UnknownCause) : lastHitBy;
    }
}
