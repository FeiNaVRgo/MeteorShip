#ifndef METEORSHIP_SPELL_H
#define METEORSHIP_SPELL_H

// What a spell is: its stats, its kind (projectile, modifier, multicast...) and the
// script hooks it attaches to the projectiles it makes. How a turret's deck turns
// spells into shots is in Payload.h.

#include <algorithm>
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include <SFML/Graphics/Sprite.hpp>
#include <SFML/System/Vector2.hpp>

#include "game/Combat/Damage.h"
#include "engine/Graphics/Light.h"
#include "game/Content/ActionTable.h"
#include "engine/ECS/Entity.h"
#include "engine/Graphics/AnimatedSprite.h"
#include "engine/Core/SharedList.h"
#include "engine/Files/JsonMarks.h"

namespace ms::engine {
    class World;
}
namespace ms::inventory {
    using engine::core::SharedList;

    enum class TriggerType {
        None,
        Collision,   // On collision with entity or wall (Contact Trigger)
        Timer,       // After timerLifeTime seconds
        Expiration   // When projectile lifetime expires
    };

    // Context passed to projectile and modifier callbacks
    struct ModifierContext {
        engine::World& world;
        engine::ecs::Entity projectileEntity{};
        std::optional<engine::ecs::Entity> targetEntity; // set only on collision / hit
        // on collision: from the target's centre towards the projectile, length 1
        // (zero when they share a centre); a rough surface normal, good for bounces
        sf::Vector2f hitNormal{};
        float deltaTime = 0.f;
        // On collision: whether the projectile survives this hit. Starts as the
        // spell's piercing / penetrating say; each on_collision hook may change it
        // (Lua: return "keep" or "destroy"), and the last one to answer decides.
        bool survives = false;
        // can_hit: whether the projectile may hit target_entity. Starts as the team
        // rules say; a hook may change it (Lua: return true or false).
        bool allowed = true;
        // on_damage: the damage about to be dealt to target_entity, crits included;
        // a hook may change it (Lua: return a number). Its type and whether it is a crit.
        float amount = 0.f;
        combat::DamageType damageType = combat::DamageType::Projectile;
        bool critical = false;
        // on_explode: the blast's reach (px), and whether the built-in blast damage
        // happens (Lua: return false to deal it yourself; the effects still play)
        float radius = 0.f;
        bool explodes = true;
        // on_release: the direction (radians) its payload's formation is centred on;
        // starts as the projectile's heading, a hook may turn it (Lua: return an angle)
        float releaseAngle = 0.f;
    };

    using ModifierFunc = std::function<void(ModifierContext&)>;

    struct ProjectileModifierHook {
        ModifierFunc onInit;      // once, when the projectile is spawned
        ModifierFunc onUpdate;    // every step (homing, gravity, trails...)
        ModifierFunc onCollision; // on a hit
        ModifierFunc onDeath;     // when the projectile dies or expires
        ModifierFunc canHit;      // before it hits something (or catches it in its blast)
        ModifierFunc onDamage;    // before its damage lands on a target
        ModifierFunc onExplode;   // when its blast (a "radius") goes off
        ModifierFunc onRelease;   // when it releases its payload (a trigger)

        using Slot = ModifierFunc ProjectileModifierHook::*;

        // every hook by its JSON / Lua name ("on_init"...), so loaders and bindings
        // can walk them instead of naming each one
        static constexpr std::array<std::pair<std::string_view, Slot>, 8> slots{{
            {"on_init", &ProjectileModifierHook::onInit},
            {"on_update", &ProjectileModifierHook::onUpdate},
            {"on_collision", &ProjectileModifierHook::onCollision},
            {"on_death", &ProjectileModifierHook::onDeath},
            {"can_hit", &ProjectileModifierHook::canHit},
            {"on_damage", &ProjectileModifierHook::onDamage},
            {"on_explode", &ProjectileModifierHook::onExplode},
            {"on_release", &ProjectileModifierHook::onRelease},
        }};

        [[nodiscard]] bool hasAnyHook() const {
            return std::ranges::any_of(slots, [this](const auto& slot) { return static_cast<bool>(this->*slot.second); });
        }
    };

    // calls the chosen hook of every hook set that has one
    template<std::ranges::input_range Hooks>
        requires std::same_as<std::ranges::range_value_t<Hooks>, ProjectileModifierHook>
    void invokeHooks(const Hooks& hooks, const ProjectileModifierHook::Slot slot, ModifierContext& context) {
        for (const auto& hook : hooks) {
            if (const auto& function = hook.*slot) function(context);
        }
    }

    // A projectile spell's "speed" when its file leaves it out (px/s). Set at load, so a
    // speed modifier adds to it rather than to nothing.
    inline constexpr float DefaultProjectileSpeed = 500.f;
    // the hitbox (px) of a projectile with no sprite and no "hitbox"
    inline constexpr float DefaultProjectileSize = 8.f;

    // Context passed to a utility spell's function when it is cast
    struct CastContext {
        engine::World& world;
        engine::ecs::Entity owner{};      // who cast it: the ship or enemy (may be gone for a payload)
        sf::Vector2f origin{};    // where the cast left from: the turret, or the projectile that released it
        float aimAngle = 0.f;     // radians, the direction the cast was aimed (its formation slot)
    };

    // runs once each time the spell is cast, instead of making a projectile
    using UtilitySpellFunc = std::function<void(CastContext&)>;

    struct ProjectileStats {
        template<typename T>
        using opt = std::optional<T>;

        MS_JSON_NOT_NEGATIVE opt<int> uses; // casts left; a spell at 0 is skipped (unset = unlimited)
        opt<float> manaDrain;
        opt<float> castDelay;
        opt<float> rechargeTime;
        opt<float> spreadModification;
        opt<float> radius; // px; a hit also damages everything this close (an explosion)
        opt<float> speed;  // refer to https://noita.wiki.gg/wiki/Spells#Spell_List_By_Type
        opt<float> critChanceBonus; // percent chance of a critical hit (CritMultiplier x damage)
        opt<float> damage;
        opt<combat::DamageType> damageType; // what its hits deal (default projectile)
        // s: how soon a piercing shot hurts a target it is still inside again (Noita's
        // "Does Damage Every"); without it, every step
        opt<float> damageEvery;

        float lifeTime{};
        opt<float> timerLifeTime;
        bool friendlyFire{};
        bool Piercing{};
        bool Penetrating{};

        MS_JSON_NAME("trigger") TriggerType triggerType = TriggerType::None;

        // Adds a modifier on top: numbers add up, flags switch on, and uses, the timer,
        // the damage type, damage_every and the trigger are replaced when the modifier
        // sets them.
        void combine(const ProjectileStats& mod) {
            constexpr auto summed = std::tuple{
                &ProjectileStats::damage, &ProjectileStats::speed, &ProjectileStats::castDelay,
                &ProjectileStats::rechargeTime, &ProjectileStats::manaDrain, &ProjectileStats::spreadModification,
                &ProjectileStats::radius, &ProjectileStats::critChanceBonus};
            constexpr auto replaced =
                std::tuple{&ProjectileStats::uses, &ProjectileStats::timerLifeTime, &ProjectileStats::damageType,
                           &ProjectileStats::damageEvery};
            constexpr auto flags = std::tuple{
                &ProjectileStats::friendlyFire, &ProjectileStats::Piercing, &ProjectileStats::Penetrating};

            std::apply([&](const auto... field) {
                ((mod.*field ? void(this->*field = (this->*field).value_or(0.f) + *(mod.*field)) : void()), ...);
            }, summed);
            std::apply([&](const auto... field) { ((mod.*field ? void(this->*field = mod.*field) : void()), ...); },
                       replaced);
            std::apply([&](const auto... field) { ((this->*field = this->*field || mod.*field), ...); }, flags);
            if (mod.lifeTime > 0.f) lifeTime += mod.lifeTime;
            if (mod.triggerType != TriggerType::None) triggerType = mod.triggerType;
        }

        // true once a spell with limited uses has none left
        [[nodiscard]] bool usedUp() const { return uses.has_value() && *uses <= 0; }

        ProjectileStats& operator+=(const ProjectileStats& other) {
            combine(other);
            return *this;
        }
    };

    enum class FormationType {
        None,
        Spread,
        BiDirectional,
        TriDirectional,
        AboveAndBelow,
        Hexagonal,
        Behind
    };

    // A formation laid out by a function (a multicast's Lua "formation"): the angles
    // (radians) for `count` shots around `baseAngleRadians`, or nullopt when it has no
    // usable answer (it failed, or gave the wrong number of angles).
    using FormationFunction = std::function<std::optional<std::vector<float>>(std::size_t count, float baseAngleRadians)>;

    class SpellFormation {
        FormationFunction function; // private, so the reflected Lua binding leaves it out

    public:
        FormationType type = FormationType::None;
        float spreadAngleDegrees = 0.f;

        SpellFormation() = default;
        explicit SpellFormation(const FormationType type, const float spreadAngleDegrees = 0.f)
            : type(type), spreadAngleDegrees(spreadAngleDegrees) {}
        explicit SpellFormation(FormationFunction function) : function(std::move(function)) {}

        [[nodiscard]] bool hasFunction() const { return static_cast<bool>(function); }

        // the function's angles when it has one and they are usable, else the built-in type's
        [[nodiscard]] std::vector<float> calculateAngles(std::size_t count, float baseAngleRadians) const;
    };

    // ---- spell kinds: the alternatives of ProjectileType ----

    class ProjectileBase {
    protected:
        ProjectileStats stats;

    public:
        ProjectileBase() = default;
        explicit ProjectileBase(ProjectileStats stats) : stats(std::move(stats)) {}

        template<typename Self>
        [[nodiscard]] auto& getStats(this Self& self) { return self.stats; }
        void setStats(ProjectileStats s) { stats = std::move(s); }
    };

    // a spell that makes a projectile and attaches its own script hooks to it;
    // the tag only keeps the kinds apart in ProjectileType
    template<typename Tag>
    class HookedSpell : public ProjectileBase {
    public:
        ProjectileModifierHook hook;

        HookedSpell() = default;
        explicit HookedSpell(ProjectileStats stats, ProjectileModifierHook hook = {})
            : ProjectileBase(std::move(stats)), hook(std::move(hook)) {}
        explicit HookedSpell(ProjectileModifierHook hook) : hook(std::move(hook)) {}
    };

    // a spell kind that is only its stats
    template<typename Tag>
    class PlainSpell : public ProjectileBase {
    public:
        using ProjectileBase::ProjectileBase;
    };

    using Projectile = HookedSpell<struct MovingProjectileTag>;
    using StaticProjectile = HookedSpell<struct StaticProjectileTag>;
    using Material = PlainSpell<struct MaterialTag>;

    // "other". With "adds_trigger" it is Noita's Add Trigger / Add Timer / Add Expiration
    // Trigger (https://noita.wiki.gg/wiki/Add_Trigger): it makes no shot of its own, but
    // fires the next projectile in the deck as a trigger spell carrying the spell after
    // it (Payload::addTrigger). Without it, it is cast like a projectile.
    class Other : public ProjectileBase {
    public:
        std::optional<TriggerType> addsTrigger;

        using ProjectileBase::ProjectileBase;
        Other(ProjectileStats stats, std::optional<TriggerType> addsTrigger)
            : ProjectileBase(std::move(stats)), addsTrigger(addsTrigger) {}
    };

    // a spell that runs a function when cast (teleport, heal, add mana...) and makes no
    // projectile; see combat::castSpell
    class Utility : public ProjectileBase {
    public:
        UtilitySpellFunc uti;
        using ProjectileBase::ProjectileBase;
        explicit Utility(UtilitySpellFunc f, ProjectileStats stats = {})
            : ProjectileBase(std::move(stats)), uti(std::move(f)) {}
    };

    // changes the stats of the spells drawn after it, and adds its hooks to them
    class ProjectileModifier : public ProjectileBase {
    public:
        ProjectileModifierHook hook;
        using ProjectileBase::ProjectileBase;

        explicit ProjectileModifier(ProjectileModifierHook h = {}, ProjectileStats stats = {})
            : ProjectileBase(std::move(stats)), hook(std::move(h)) {}
    };

    class Multicast : public ProjectileBase {
    public:
        std::optional<SpellFormation> formation;
        int draw = 1;

        Multicast() = default;
        explicit Multicast(const int drawCount, std::optional<SpellFormation> formation = std::nullopt,
                           ProjectileStats stats = {})
            : ProjectileBase(std::move(stats)), formation(std::move(formation)), draw(drawCount) {}
    };

    using ProjectileType = std::variant<Projectile, StaticProjectile, Utility, ProjectileModifier, Material,
                                        Multicast, Other>;

    // the spell kind's own hook, for the kinds that have one
    [[nodiscard]] inline const ProjectileModifierHook* ownHook(const ProjectileType& type) {
        return std::visit([]<typename K>(const K& kind) -> const ProjectileModifierHook* {
            if constexpr (requires { kind.hook; }) return &kind.hook;
            else return nullptr;
        }, type);
    }

    class Spell {
        std::string id; // its definition's "id" (set by the Catalog); what a saved run keeps of it
        std::string name = "Unnamed";
        std::string description; // "description": a line for its card; empty = say what its kind does
        std::optional<sf::Sprite> icon;
        std::optional<engine::graphics::AnimatedSprite> projectileSprite;
        float projectileGlow = 3.5f;
        std::optional<sf::Vector2f> projectileSize; // "hitbox": [w, h]; else the sprite's size
        std::optional<engine::graphics::Light> projectileLight;
        std::shared_ptr<const content::ActionTable> effects;
        ProjectileType type = Projectile{};

    public:
        Spell() = default;

        explicit Spell(std::string name, ProjectileType type = Projectile{}, std::optional<sf::Sprite> icon = std::nullopt,
                       std::optional<engine::graphics::AnimatedSprite> projectileSprite = std::nullopt)
            : name(std::move(name)),
              icon(std::move(icon)),
              projectileSprite(std::move(projectileSprite)),
              type(std::move(type)) {}

        template<typename Self>
        [[nodiscard]] auto& getProjectileType(this Self& self) { return self.type; }
        [[nodiscard]] const std::string& getId() const { return id; }
        void setId(std::string definitionId) { id = std::move(definitionId); }
        [[nodiscard]] const std::string& getName() const { return name; }
        [[nodiscard]] const std::string& getDescription() const { return description; }
        void setDescription(std::string text) { description = std::move(text); }
        [[nodiscard]] const sf::Sprite* getIcon() const { return icon ? &*icon : nullptr; }
        void setIcon(sf::Sprite s) { icon = std::move(s); }

        [[nodiscard]] const engine::graphics::AnimatedSprite* getProjectileSprite() const {
            return projectileSprite ? &*projectileSprite : nullptr;
        }
        void setProjectileSprite(engine::graphics::AnimatedSprite s) { projectileSprite = std::move(s); }
        // how brightly its projectiles glow (Drawable::glow); "glow" in the spell's JSON
        [[nodiscard]] float getProjectileGlow() const { return projectileGlow; }
        void setProjectileGlow(const float g) { projectileGlow = g; }
        // "hitbox": [w, h] in px, the projectile's hitbox; nullopt: its sprite's size
        [[nodiscard]] const std::optional<sf::Vector2f>& getProjectileSize() const { return projectileSize; }
        void setProjectileSize(std::optional<sf::Vector2f> size) { projectileSize = size; }
        // the light its projectiles carry ("light"; by default one in the sprite's colour)
        [[nodiscard]] const std::optional<engine::graphics::Light>& getProjectileLight() const { return projectileLight; }
        void setProjectileLight(std::optional<engine::graphics::Light> light) { projectileLight = std::move(light); }
        // "effects": its projectiles' own action effects ("impact", "launch", ...)
        [[nodiscard]] const std::shared_ptr<const content::ActionTable>& getEffects() const { return effects; }
        void setEffects(std::shared_ptr<const content::ActionTable> table) { effects = std::move(table); }

        template<typename Self>
        [[nodiscard]] auto& getStats(this Self& self) {
            return std::visit([](auto& kind) -> auto& { return kind.getStats(); }, self.type);
        }

        template<typename Kind>
        [[nodiscard]] bool is() const { return std::holds_alternative<Kind>(type); }

        [[nodiscard]] bool isModifier() const { return is<ProjectileModifier>(); }
        [[nodiscard]] bool isMulticast() const { return is<Multicast>(); }
        [[nodiscard]] bool isProjectile() const { return is<Projectile>() || is<StaticProjectile>() || is<Material>(); }
        [[nodiscard]] bool isUtility() const { return is<Utility>(); }
        [[nodiscard]] bool hasTrigger() const { return getStats().triggerType != TriggerType::None; }
    };

    // A spell ready to be fired: its stats with every modifier applied, its hooks, and
    // what it releases when its trigger goes off.
    struct ShootableSpell {
        Spell spell;
        ProjectileStats finalStats;
        SpellFormation payloadFormation;
        SharedList<ProjectileModifierHook> modifierHooks;
        // Nested payload: spells triggered on collision/timer/death
        SharedList<ShootableSpell> payload;
    };
}

#endif //METEORSHIP_SPELL_H
