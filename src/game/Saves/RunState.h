#ifndef METEORSHIP_RUNSTATE_H
#define METEORSHIP_RUNSTATE_H

// Turning items into save data and back: by their definition id, with what changes during a run
// (uses, slots, mana). What that is for each kind, its descriptor says (game/Items/ItemType.h:
// Saved, save and restore). The rest of a run is saved as it is (run::RunSaver), and its
// entities as chunk records (engine/Spatial/ChunkMap.h, exportChunks).

#include <optional>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <variant>
#include <vector>

#include <boost/json/fwd.hpp>

#include "engine/Saves/Serialization.h"
#include "game/Inventory/Inventory.h"
#include "game/Inventory/Item.h"
#include "game/Items/ItemTypes.h"

namespace ms::content {
    class Catalog;
}

namespace ms::saves {
    // An item of any kind, lying in space or in a slot; written under its kind's name:
    // {"spell": {"id": "mend", "uses": 3}}.
    struct ItemSave {
        template<typename... Ts>
        using AnyOf = std::variant<std::monostate, items::SavedOf<Ts>...>;
        inventory::ItemTypes::apply<AnyOf> held; // monostate: nothing

        // what was saved of a T; nullptr when it is of another kind
        template<inventory::ItemClass T>
        [[nodiscard]] const items::SavedOf<T>* as() const { return std::get_if<items::SavedOf<T>>(&held); }
    };

    // What the ship carries: for every kind the saved items in its slots (or its list), in order,
    // nullopt for an empty one; written as a list under the kind's plural: {"spells": [...], "turrets": [...]}.
    struct InventorySave {
        template<typename... Ts>
        using Rows = std::tuple<std::vector<std::optional<items::SavedOf<Ts>>>...>;
        inventory::ItemTypes::apply<Rows> rows;

        template<inventory::ItemClass T, typename Self>
        [[nodiscard]] auto& of(this Self& self) { return std::get<inventory::ItemTypes::indexOf<T>>(self.rows); }
    };

    boost::json::value tag_invoke(engine::saves::to_json_tag, const ItemSave& save);
    ItemSave tag_invoke(engine::saves::from_json_tag, std::type_identity<ItemSave>, const boost::json::value& json);
    boost::json::value tag_invoke(engine::saves::to_json_tag, const InventorySave& save);
    InventorySave tag_invoke(engine::saves::from_json_tag, std::type_identity<InventorySave>, const boost::json::value& json);

    [[nodiscard]] ItemSave saveItem(const inventory::Item& item);
    // The catalog's item with what was saved put back on it; nullopt for one that holds
    // nothing, and, logged once, for an id the catalog doesn't have (a definition that was
    // removed).
    [[nodiscard]] std::optional<inventory::Item> loadItem(const content::Catalog& catalog, const ItemSave& saved);

    // the catalog's item of that kind and id; nullptr, logged once, when it has none
    [[nodiscard]] const inventory::Item* findSaved(const content::Catalog& catalog, inventory::ItemKind kind, std::string_view id);
    // loadItem for one known to be a T (a spell in a turret's slot)
    template<inventory::ItemClass T>
    [[nodiscard]] std::optional<T> loadItemAs(const content::Catalog& catalog, const items::SavedOf<T>& saved) {
        const auto* known = findSaved(catalog, inventory::kindOf<T>, saved.id);
        if (!known) return std::nullopt;
        T item = *known->template as<T>();
        items::ItemType<T>::restore(item, saved, catalog);
        return item;
    }

    // every slot of every kind
    [[nodiscard]] InventorySave saveInventory(const inventory::Inventory& inventory);
    // Puts the saved items into the inventory's slots (an empty saved slot leaves its as it is;
    // a list gets them at its end). What the catalog can't make is left out, and so is what
    // there is no slot for any more.
    void loadInventory(const content::Catalog& catalog, const InventorySave& saved, inventory::Inventory& inventory);
}

#endif //METEORSHIP_RUNSTATE_H
