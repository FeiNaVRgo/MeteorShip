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
//   pickup      subject is the ship that picked up a spell
//   pickup_scrap  subject is the ship that picked up scrap
//   shop_open, shop_buy  no subject; shop_repair  subject is the ship
//   spawn       subject was just made from a definition (an enemy, the ship)
//   wave_start  no subject
// For the player's ship the defaults are looked up as "player_<action>" first.
// Lua can trigger any name, so mods can add their own actions, and listen to any with
// effects.on(action, fn); those listeners run after the JSON effects.

#include <optional>
#include <string_view>

#include <SFML/System/Vector2.hpp>

#include "Components/Damage.h"
#include "Components/Light.h"
#include "Content/ActionTable.h"
#include "ECS/Entity.h"
#include "Graphics/ShaderEffect.h"

namespace ms {
    class Game;
    class World;
}

namespace ms::utility {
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
        ecs::Entity source = ecs::NullEntity;   // "source": hit, crit, impact: who is credited; death: the killer
        ecs::Entity projectile = ecs::NullEntity; // "projectile": hit, crit: the shot that did it
        ecs::Entity target = ecs::NullEntity;   // "target": impact: what the projectile hit
        std::optional<float> radius;            // "radius": explode: the blast's reach in px
    };

    // Runs the effects for `action` on `subject` (NullEntity for none). `position`
    // defaults to the subject's.
    void triggerAction(World& world, std::string_view action, ecs::Entity subject,
                       std::optional<sf::Vector2f> position = std::nullopt, const ActionDetails& details = {});

    // A ShaderEffect for the named shader asset; shader is nullptr (and a warning is
    // logged once) when there is no such shader.
    [[nodiscard]] graphics::ShaderEffect makeShaderEffect(World& world, std::string_view shaderName, float duration,
                                                          const std::vector<content::UniformSpec>& uniforms = {});
    [[nodiscard]] graphics::ShaderEffect makeShaderEffect(utility::AssetManager& assets, std::string_view shaderName,
                                                          float duration,
                                                          const std::vector<content::UniformSpec>& uniforms = {});

    // Calls every Lua effects.every_frame(fn) function with the frame time.
    void runFrameHooks(Game& game, float deltaTime);

    // a timed shader on the entity; false if it has nothing to draw or the shader is missing
    bool addEntityShader(World& world, ecs::Entity entity, graphics::ShaderEffect effect);
    // a shader the entity keeps until clearEntityShaders
    bool setEntityMaterial(World& world, ecs::Entity entity, graphics::ShaderEffect effect);
    void clearEntityShaders(World& world, ecs::Entity entity);

    // A full-screen shader. Unless `stack`, a running effect with the same shader is
    // restarted instead of adding a second. Returns its id (0 if it didn't start, or
    // when the player turned screen effects off).
    int addScreenShader(World& world, graphics::ShaderEffect effect, bool stack = false);

    // a light at `position` that fades out over `duration` seconds
    ecs::Entity flashLight(World& world, sf::Vector2f position, components::Light light, float duration);
}

#endif //METEORSHIP_ACTIONS_H
