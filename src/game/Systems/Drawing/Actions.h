#ifndef METEORSHIP_ACTIONS_H
#define METEORSHIP_ACTIONS_H

// Running action effects (see Content/ActionTable.h and SHADERS.md), and the calls
// behind them that Lua uses too.
//
// The game triggers these actions; `subject` is the entity it happens to:
//   hit         subject took damage (systems::dealDamage: a shot, ramming, Lua's ecs:damage)
//   crit        subject took a critical hit (after "hit")
//   impact      subject is the projectile that landed
//   explode     subject is a projectile with a radius that went off
//   death       subject died (still there while the effects run)
//   fire        subject's turret fired (at the muzzle)
//   launch      subject is a projectile that was just fired
//   pickup      subject is the ship that picked up a spell or turret
//   pickup_scrap  subject is the ship that picked up scrap
//   throw_item  subject is the item thrown out of the inventory (just spawned)
//   shop_open, shop_buy  no subject; shop_repair  subject is the ship
//   report_tick, report_stamp  no subject: a line or kill mark showing on the run report,
//               and its LOST TO stamp
//   spawn       subject was just made from a definition (an enemy, the ship)
//   wave_start  no subject
//   expire      subject is a projectile whose life or timer ran out
//   release     subject is a trigger projectile releasing its payload
//   recharge    subject is the turret (player) or the enemy whose deck recharged
//   low_health  subject dropped to LowHealthFraction of its health or below
//   invulnerable_end  subject can be hurt again
//   pickup_expiring   subject is a pickup about to vanish (it blinks by default)
//   return, despawn   subject is an enemy left far behind: brought back, or removed
//   swallow     subject crossed a black hole's horizon (details.source is the hole, whose
//               own "swallow" effects come first); then it dies or is removed
// For the player's ship the defaults are looked up as "player_<action>" first.
// Lua can trigger any name, so mods can add their own actions, and listen to any with
// effects.on(action, fn); those listeners run after the JSON effects.

#include <memory>
#include <optional>
#include <string_view>

#include <SFML/System/Vector2.hpp>

#include "game/Components/Damage.h"
#include "engine/Components/Light.h"
#include "game/Content/ActionTable.h"
#include "engine/ECS/Entity.h"
#include "engine/Graphics/ShaderEffect.h"

namespace ms::engine {
    class World;
}

namespace ms {
    class Game;
}

namespace ms::engine::utility {
    class AssetManager;
}
namespace ms::systems {
    // What else is known when an action happens. Effects use `scale`; Lua gets the
    // rest as a table, the 5th argument of effects.on listeners and "lua" effects, with
    // only the fields that are set (Lua names in quotes).
    struct ActionDetails {
        float scale = 1.f;                      // "scale": sprite effects' size (explode: grows with the blast)
        std::optional<float> amount;            // "amount": hit, crit: the damage that landed
        bool critical = false;                  // "critical": hit, crit (given with amount)
        std::optional<components::DamageType> damageType; // "damage_type": hit, crit (ComponentDamageType)
        engine::ecs::Entity source = engine::ecs::NullEntity;   // "source": hit, crit, impact: who is credited; death: the killer
        engine::ecs::Entity projectile = engine::ecs::NullEntity; // "projectile": hit, crit: the shot that did it
        engine::ecs::Entity target = engine::ecs::NullEntity;   // "target": impact: what the projectile hit
        std::optional<float> radius;            // "radius": explode: the blast's reach in px
        // not for Lua: effects to use before the subject's own and the defaults (a
        // turret's "effects" for its "fire" and "recharge", which happen on the ship)
        std::shared_ptr<const content::ActionTable> effects;
    };

    // Runs the effects for `action` on `subject` (NullEntity for none). `position`
    // defaults to the subject's.
    void triggerAction(engine::World& world, std::string_view action, engine::ecs::Entity subject,
                       std::optional<sf::Vector2f> position = std::nullopt, const ActionDetails& details = {});

    // A ShaderEffect for the named shader asset; shader is nullptr (and a warning is
    // logged once) when there is no such shader.
    [[nodiscard]] engine::graphics::ShaderEffect makeShaderEffect(engine::World& world, std::string_view shaderName, float duration,
                                                          const std::vector<content::UniformSpec>& uniforms = {});
    [[nodiscard]] engine::graphics::ShaderEffect makeShaderEffect(engine::utility::AssetManager& assets, std::string_view shaderName,
                                                          float duration,
                                                          const std::vector<content::UniformSpec>& uniforms = {});

    // Calls every Lua effects.every_frame(fn) function with the frame time.
    void runFrameHooks(Game& game, float deltaTime);

    // a timed shader on the entity; false if it has nothing to draw or the shader is missing
    bool addEntityShader(engine::World& world, engine::ecs::Entity entity, engine::graphics::ShaderEffect effect);
    // a shader the entity keeps until clearEntityShaders
    bool setEntityMaterial(engine::World& world, engine::ecs::Entity entity, engine::graphics::ShaderEffect effect);
    void clearEntityShaders(engine::World& world, engine::ecs::Entity entity);

    // A full-screen shader. Unless `stack`, a running effect with the same shader is
    // restarted instead of adding a second. Returns its id (0 if it didn't start, or
    // when the player turned screen effects off).
    int addScreenShader(engine::World& world, engine::graphics::ShaderEffect effect, bool stack = false);

    // a light at `position` that fades out over `duration` seconds
    engine::ecs::Entity flashLight(engine::World& world, sf::Vector2f position, engine::components::Light light, float duration);
}

#endif //METEORSHIP_ACTIONS_H
