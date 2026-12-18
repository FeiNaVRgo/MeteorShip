#ifndef METEORSHIP_HELDITEM_H
#define METEORSHIP_HELDITEM_H

// On a spell or turret lying in space: the item as a save keeps it (by its definition id,
// with the uses, slots and mana it had), so a chunk or a saved run can make it again
// (EntityFactory::spawnItem gives it one; the game's make reads it back, RunState.h).

#include "engine/ECS/ComponentMark.h"
#include "game/Saves/SaveData.h"

namespace ms::saves {
    struct MS_COMPONENT_WITH(.fields = LuaFields::None, .save = true) HeldItem {
        ItemSave item;
    };
}

#endif //METEORSHIP_HELDITEM_H
