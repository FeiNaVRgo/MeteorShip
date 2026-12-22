#ifndef METEORSHIP_TRAITDEFINITION_H
#define METEORSHIP_TRAITDEFINITION_H

// What an item's file says the item does for the ship that has it (Ship/Traits.h):
//
//   "script": "scripts/lua/relics/coolant.lua",
//   "stats": { "fire_rate": 1.15 },                        // ShipStatList's names
//   "behavior": { "on_kill": "coolant_on_kill" },          // hooks, and the script's functions for them
//   "abilities": [{ "name": "Vent", "cooldown": 10, "duration": 2, "use": "vent", "on_end": "vent_end" }]
//
// All of it optional. An item kind's descriptor reads it with this, keeps what it gets in the
// item, and hands it out as traitOf (game/Items/ItemType.h).

#include <memory>
#include <string_view>

namespace ms::engine::files::json {
    class Reader;
}
namespace ms::ship {
    struct Trait;
}

namespace ms::content {
    struct LoadContext;

    // nullptr when the file says none of it. A stat, hook or key that doesn't exist, or a
    // function that isn't in the script, fails the file.
    [[nodiscard]] std::shared_ptr<const ship::Trait> readTrait(const engine::files::json::Reader& file, const LoadContext& context);

    // fails the file when its description has something in {} that isn't a number (inventory::textAt)
    void checkDescription(const engine::files::json::Reader& file, std::string_view description);
}

#endif //METEORSHIP_TRAITDEFINITION_H
