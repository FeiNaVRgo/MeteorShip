#include "game/Saves/RunState.h"

#include <algorithm>
#include <string>
#include <utility>

#include <boost/json.hpp>

#include "engine/Core/Log.h"
#include "engine/Saves/Archive.h"
#include "game/Content/Catalog.h"

namespace ms::saves {
    using engine::saves::from_json_tag;
    using engine::saves::to_json_tag;
    using inventory::ItemTypes;
    using inventory::kindOf;

    // ---- as JSON ----

    boost::json::value tag_invoke(to_json_tag, const ItemSave& save) {
        engine::saves::Writer out;
        ItemTypes::forEach([&]<typename T>() {
            if (const auto* held = save.as<T>()) out[nameOf(kindOf<T>)] << *held;
        });
        return std::move(out).json();
    }

    ItemSave tag_invoke(from_json_tag, std::type_identity<ItemSave>, const boost::json::value& json) {
        const engine::saves::Reader in(json);
        ItemSave save;
        ItemTypes::forEach([&]<typename T>() {
            // (older files name every kind, null for those it isn't)
            std::optional<items::SavedOf<T>> held;
            in[nameOf(kindOf<T>)] >> held;
            if (held && std::holds_alternative<std::monostate>(save.held)) save.held = std::move(*held);
        });
        return save;
    }

    boost::json::value tag_invoke(to_json_tag, const InventorySave& save) {
        engine::saves::Writer out;
        ItemTypes::forEach([&]<typename T>() { out[pluralOf(kindOf<T>)] << save.of<T>(); });
        return std::move(out).json();
    }

    InventorySave tag_invoke(from_json_tag, std::type_identity<InventorySave>, const boost::json::value& json) {
        const engine::saves::Reader in(json);
        InventorySave save;
        ItemTypes::forEach([&]<typename T>() { in[pluralOf(kindOf<T>)] >> save.of<T>(); });
        return save;
    }

    // ---- items ----

    ItemSave saveItem(const inventory::Item& item) {
        return item.visit([]<typename T>(const T& held) { return ItemSave{items::ItemType<T>::save(held)}; });
    }

    std::optional<inventory::Item> loadItem(const content::Catalog& catalog, const ItemSave& saved) {
        std::optional<inventory::Item> item;
        ItemTypes::forEach([&]<typename T>() {
            if (const auto* held = saved.as<T>()) item = loadItemAs<T>(catalog, *held);
        });
        return item;
    }

    const inventory::Item* findSaved(const content::Catalog& catalog, const inventory::ItemKind kind, const std::string_view id) {
        const auto* known = catalog.find(kind, id);
        if (!known) {
            engine::log::writeOnce<engine::log::Level::Warn>(
                "saved " + std::string(nameOf(kind)) + " " + std::string(id),
                "The saved run has {} '{}', which no definition has any more; it is left out", nameOf(kind), id);
        }
        return known;
    }

    InventorySave saveInventory(const inventory::Inventory& inventory) {
        const auto loadout = inventory.saveLoadout();
        InventorySave saved;
        ItemTypes::forEach([&]<typename T>() {
            for (const auto& slot : loadout.of<T>()) {
                saved.of<T>().push_back(slot ? std::optional(items::ItemType<T>::save(*slot)) : std::nullopt);
            }
        });
        return saved;
    }

    void loadInventory(const content::Catalog& catalog, const InventorySave& saved, inventory::Inventory& inventory) {
        auto loadout = inventory.saveLoadout();
        ItemTypes::forEach([&]<typename T>() {
            auto& slots = loadout.of<T>();
            const auto& row = saved.of<T>();
            for (std::size_t slot = 0; slot < slots.size() && slot < row.size(); ++slot) {
                if (row[slot]) slots[slot] = loadItemAs<T>(catalog, *row[slot]);
            }
        });
        inventory.restoreLoadout(loadout);
    }
}
