// Link-only stand-ins for engine functions that need a running Game (a window, audio,
// a World). Inventory/Turret.cpp refers to them from Turret::shoot, which the tests
// never call; they let the tests link the turret and payload code on its own. Calling
// one means a test reached code it can't run, so it stops the test run loudly.

#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string_view>

#include "game/Systems/Drawing/Actions.h"
#include "game/Systems/Drawing/Effects.h"
#include "game/Systems/Projectiles/ProjectileSpawner.h"

namespace {
    [[noreturn]] void unavailable(const char* function) {
        std::fprintf(stderr, "%s needs a running game and can't be called from the unit tests\n", function);
        std::abort();
    }
}

namespace ms::systems {
    engine::ecs::Entity castSpell(engine::World&, engine::ecs::Entity, sf::Vector2f, float, float, const inventory::ShootableSpell&) {
        unavailable("systems::castSpell");
    }

    void playSound(engine::World&, std::string_view, float) { unavailable("systems::playSound"); }

    void triggerAction(engine::World&, std::string_view, engine::ecs::Entity, std::optional<sf::Vector2f>, const ActionDetails&) {
        unavailable("systems::triggerAction");
    }
}
