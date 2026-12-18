#ifndef METEORSHIP_TURRET_H
#define METEORSHIP_TURRET_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include <SFML/Graphics/Sprite.hpp>

#include "engine/Scripting/LuaMarks.h"

#include "engine/ECS/Entity.h"
#include "game/Inventory/Spell.h"

namespace ms::engine {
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
        std::size_t capacity = 0;    // how many spell slots the turret has
        float spread = 0.f;          // degrees either side of the aim, plus spells' spread_modification
        float speedMultiplier = 1.f;
    };

    enum class TurretTargetMode {
        Automatic,
        Manual
    };

    // What a turret's "target" function gets (Lua: TargetContext).
    struct TargetContext {
        engine::World& world;
        engine::ecs::Entity owner{};   // the ship carrying the turret
        sf::Vector2f origin{}; // where the turret sits
    };

    // A target function's answer: an entity or a point to aim at, or neither (the
    // turret holds fire). TurretSystem looks the entity's position up.
    struct TurretTarget {
        engine::ecs::Entity entity = engine::ecs::NullEntity;
        std::optional<sf::Vector2f> point;
    };

    // What a turret's "spread_function" gets for each shot (Lua: SpreadContext).
    struct SpreadContext {
        engine::World& world;
        engine::ecs::Entity owner{};
        float aimAngle = 0.f;      // radians: where this shot is aimed (its formation slot)
        MS_LUA_NAME("spread") float spreadDegrees = 0.f; // the turret's spread plus the spell's spread_modification
        std::size_t index = 0;     // this shot's place in the cast, from 1
        std::size_t count = 0;     // how many shots the cast has
        std::uint64_t shotNumber = 0; // how many shots this turret has fired before, for patterns
    };

    // "spread_function" in a turret's JSON: where each shot goes instead of a random angle
    // within the spread. nullopt (its Lua function failed) uses the random spread.
    using SpreadFunction = std::function<std::optional<float>(SpreadContext&)>;

    // "target" in a turret's JSON: picks what the turret aims at in automatic mode,
    // instead of the nearest enemy on screen. nullopt means it had no answer (its Lua
    // function failed and was switched off), and the nearest enemy is used.
    using TargetPicker = std::function<std::optional<TurretTarget>(TargetContext&)>;


    class Turret {
        using SpellsOrder = std::vector<std::optional<Spell>>;
        using DeckOrder   = std::vector<std::size_t>;

        std::string id;   // its definition's "id" (set by the Catalog); what a saved run keeps of it
        std::string name;
        std::string description; // "description": a line for its card
        std::optional<sf::Sprite> icon;
        SpellsOrder spellOrder;// for ui
        TurretStats stats;
        float mana;
        float castDelayRemaining = 0.f;
        float rechargeRemaining = 0.f;
        float cycleRechargeModifier = 0.f;
        DeckOrder deckOrder;
        std::size_t deckCursor = 0;
        TurretTargetMode targetMode = TurretTargetMode::Automatic;
        std::function<bool(engine::World&, engine::ecs::Entity, sf::Vector2f, float)> onFire;
        TargetPicker targetPicker;
        SpreadFunction spreadFunction;
        std::shared_ptr<const content::ActionTable> effects;
        std::uint64_t shotsFired = 0; // every projectile it has fired, for spread patterns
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
                        const TurretStats& stats = {});

        TurretIterator begin() { return {&spellOrder, &deckOrder, 0}; }
        TurretIterator end() { return {&spellOrder, &deckOrder, deckOrder.size()}; }
        TurretIterator current() { return {&spellOrder, &deckOrder, deckCursor}; }

        const std::string& getId() const { return id; }
        void setId(std::string definitionId) { id = std::move(definitionId); }
        const std::string& getName() const { return name; }
        const std::string& getDescription() const { return description; }
        void setDescription(std::string text) { description = std::move(text); }
        const sf::Sprite* getIcon() const { return icon ? &*icon : nullptr; }
        // its spell slots in deck order (empty ones too), for showing what it holds
        const SpellsOrder& getSpells() const { return spellOrder; }
        std::size_t capacity() const { return stats.capacity; }
        const TurretStats& getStats() const { return stats; }
        float getMana() const { return mana; }
        std::size_t getDeckCursor() const { return deckCursor; }
        float getCastDelayRemaining() const { return castDelayRemaining; }
        float getRechargeRemaining() const { return rechargeRemaining; }
        TurretTargetMode getTargetMode() const { return targetMode; }
        void setTargetMode(TurretTargetMode mode) { targetMode = mode; }
        TurretTargetMode toggleTargetMode();
        // counts the cooldowns down; true on the call that finished a recharge
        bool updateCooldown(float elapsedTime) { return updateCooldown(elapsedTime, elapsedTime); }
        // the same, with cast delay and recharge counted down by cooldownTime and mana
        // filled for manaTime (a pilot who fires faster: more cooldown time per step)
        bool updateCooldown(float cooldownTime, float manaTime);
        bool readyToShoot() const {
            return castDelayRemaining <= 0.f && rechargeRemaining <= 0.f;
        }
        void shoot(engine::World& world, engine::ecs::Entity owner, sf::Vector2f origin,
                   float aimAngleRadians);
        // sound played once per shot (a file name in assets/sounds; empty = silent)
        void setFireSound(std::string sound, const float volume) {
            fireSound = std::move(sound);
            fireVolume = volume;
        }
        void setOnFireHook(std::function<bool(engine::World&, engine::ecs::Entity, sf::Vector2f, float)> hook) {
            onFire = std::move(hook);
        }
        void setTargetPicker(TargetPicker picker) { targetPicker = std::move(picker); }
        // "effects": its own "fire" / "recharge" effects (a muzzle flash), before the ship's
        [[nodiscard]] const std::shared_ptr<const content::ActionTable>& getEffects() const { return effects; }
        void setEffects(std::shared_ptr<const content::ActionTable> table) { effects = std::move(table); }
        void setSpreadFunction(SpreadFunction function) { spreadFunction = std::move(function); }

        // The target function's pick; nullopt without one (or when it had no answer).
        // A copy of the function runs, so it may change the inventory or the turret.
        std::optional<TurretTarget> pickTarget(engine::World& world, const engine::ecs::Entity owner, const sf::Vector2f origin) const {
            if (!targetPicker) return std::nullopt;
            const auto picker = targetPicker;
            TargetContext context{.world = world, .owner = owner, .origin = origin};
            return picker(context);
        }
        void resetDeck();
        // puts a spell into a slot (for turrets that live outside the Inventory, such
        // as enemy weapons); false if the slot doesn't exist
        bool setSpell(std::size_t slot, Spell spell);
        // empties a slot; false if the slot doesn't exist
        bool clearSpell(std::size_t slot);
        // its mana, kept between 0 and its most (a saved run's turret)
        void setMana(float value);

    private:
        friend class Inventory;
        friend class Payload;
    };
}

#endif //METEORSHIP_TURRET_H
