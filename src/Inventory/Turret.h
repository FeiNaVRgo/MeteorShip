#ifndef METEORSHIP_TURRET_H
#define METEORSHIP_TURRET_H

#include <cstddef>
#include <functional>
#include <iterator>
#include <limits>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include <SFML/Graphics/Sprite.hpp>

#include "ECS/ECS.h"
#include "Spell.h"

namespace ms {
    class World;
}

namespace ms::inventory {
    struct TurretStats {
        bool shuffle = false;
        std::size_t spellsPerCast = 1;
        float castDelay = 0.f;
        float rechargeTime = 0.35f;
        float manaMax = 100.f;
        float manaChargeSpeed = 10.f;
        std::size_t capacity = std::numeric_limits<std::size_t>::max();
        float spread = 0.f;
        float speedMultiplier = 1.f;
    };

    enum class TurretTargetMode {
        Automatic,
        Manual
    };


    class Turret {
        using SpellsOrder = std::vector<std::optional<Spell>>;
        using DeckOrder   = std::vector<std::size_t>;

        std::string name;
        std::optional<sf::Sprite> icon;
        SpellsOrder spellOrder;// for ui
        TurretStats stats;
        float mana;
        float castDelayRemaining = 0.f;
        float rechargeRemaining = 0.f;
        float cycleRechargeModifier = 0.f;
        DeckOrder deckOrder;
        std::size_t deckCursor = 0;
        std::mt19937 randomEngine{std::random_device{}()}; //this is bs btw generation of random  numbers should be delegated to its own class (singleton i think)
        TurretTargetMode targetMode = TurretTargetMode::Automatic;
        std::function<bool(World&, ecs::Entity, sf::Vector2f, float)> onFire;
        std::string fireSound = "shoot";
        float fireVolume = 0.4f;

    public:

        class TurretIterator {
            SpellsOrder* spells = nullptr;
            const DeckOrder* deck = nullptr;
            std::size_t index = 0;

            TurretIterator(SpellsOrder* spells, const DeckOrder* deck, const std::size_t index)
                : spells(spells), deck(deck), index(index) {}

            friend class Turret;

        public:
            using iterator_category = std::forward_iterator_tag;
            using value_type = Spell;
            using difference_type = std::ptrdiff_t;
            using reference = Spell&;
            using pointer = Spell*;

            TurretIterator() = default;

            reference operator*() const { return *(*spells)[(*deck)[index]]; }
            pointer operator->() const { return &operator*(); }

            TurretIterator& operator++() {
                ++index;
                return *this;
            }

            TurretIterator operator++(int) {
                TurretIterator previous = *this;
                ++*this;
                return previous;
            }

            bool operator==(const TurretIterator&) const = default;
        };

        explicit Turret(std::string name, std::optional<sf::Sprite> icon = std::nullopt,
                        std::size_t spellSlotCount = 0, const TurretStats& stats = {});

        TurretIterator begin() { return {&spellOrder, &deckOrder, 0}; }
        TurretIterator end() { return {&spellOrder, &deckOrder, deckOrder.size()}; }
        TurretIterator current() { return {&spellOrder, &deckOrder, deckCursor}; }

        const std::string& getName() const { return name; }
        const sf::Sprite* getIcon() const { return icon ? &*icon : nullptr; }
        std::size_t spellSlotCount() const { return spellOrder.size(); }
        std::size_t capacity() const { return stats.capacity; }
        const TurretStats& getStats() const { return stats; }
        float getMana() const { return mana; }
        std::size_t getDeckCursor() const { return deckCursor; }
        float getCastDelayRemaining() const { return castDelayRemaining; }
        float getRechargeRemaining() const { return rechargeRemaining; }
        TurretTargetMode getTargetMode() const { return targetMode; }
        void setTargetMode(TurretTargetMode mode) { targetMode = mode; }
        TurretTargetMode toggleTargetMode();
        void updateCooldown(float elapsedTime);
        bool readyToShoot() const {
            return castDelayRemaining <= 0.f && rechargeRemaining <= 0.f;
        }
        void shoot(World& world, ecs::Entity owner, sf::Vector2f origin,
                   float aimAngleRadians);
        // sound played once per shot (a file name in assets/sounds; empty = silent)
        void setFireSound(std::string sound, const float volume) {
            fireSound = std::move(sound);
            fireVolume = volume;
        }
        void setOnFireHook(std::function<bool(World&, ecs::Entity, sf::Vector2f, float)> hook) {
            onFire = std::move(hook);
        }
        void resetDeck();
        // puts a spell into a slot (for turrets that live outside the Inventory, such
        // as enemy weapons); false if the slot doesn't exist
        bool setSpell(std::size_t slot, Spell spell);
        std::size_t addSpellSlot();
        bool removeSpellSlot(std::size_t index);
        bool resizeSpellSlots(std::size_t count);

    private:
        friend class Inventory;
        friend class Payload;
    };
}

#endif //METEORSHIP_TURRET_H
