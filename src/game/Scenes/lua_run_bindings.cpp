// installRunApi: see lua_run_bindings.h
#include "game/Scenes/lua_run_bindings.h"

#include <optional>
#include <string>
#include <tuple>

#include <sol/sol.hpp>

#include "game/Inventory/Inventory.h"
#include "game/Items/ItemTypes.h"
#include "game/Screens/Ui.h"

namespace ms::scenes {
    using run::MenuAction;
    using run::ShopAction;

    namespace {
        // a slot from Lua: { collection = "backpack" | "mount" | "turret", index, turret } (from 1);
        // one in a list the loadout has by its kind's name: { collection = "relics", index }
        std::optional<inventory::SlotAddress> slotOf(const sol::object& value) {
            using inventory::ItemKind;
            if (value.get_type() != sol::type::table) return std::nullopt;
            const auto table = value.as<sol::table>();
            const auto collection = table.get_or<std::string>("collection", "");
            const int index = table.get_or("index", 0);
            const int turret = table.get_or("turret", 0);
            if (index < 1) return std::nullopt;
            const auto at = static_cast<std::size_t>(index - 1);
            if (collection == "backpack") return inventory::SlotAddress{ItemKind::Spell, at};
            if (collection == "mount") return inventory::SlotAddress{ItemKind::Turret, at};
            if (collection == "turret" && turret >= 1) {
                return inventory::SlotAddress{ItemKind::Spell, at, static_cast<std::size_t>(turret - 1)};
            }
            for (const auto kind : inventory::AllItemKinds) {
                if (collection == inventory::pluralOf(kind)) return inventory::SlotAddress{kind, at};
            }
            return std::nullopt;
        }
    }

    void installRunApi(sol::state& lua, run::CurrentRun& run, inventory::Inventory& inventory, screens::Ui& ui) {
        auto api = lua.create_named_table("run");
        // the loadout: what is where, moved at once (drag and drop)
        api.set_function("move", [&run, &inventory, &ui](const sol::object& from, const sol::object& to) -> std::tuple<std::string, bool> {
            const auto source = slotOf(from);
            const auto destination = slotOf(to);
            if (!source || !destination || !run.playing()) return {std::string(), false};
            const auto result = inventory.moveItem(*source, *destination);
            ui.showMessage(result.message);
            return {result.message, result.action != inventory::MoveAction::Rejected};
        });
        api.set_function("can_move", [&inventory](const sol::object& from, const sol::object& to) {
            const auto source = slotOf(from);
            const auto destination = slotOf(to);
            return source && destination && inventory.canMove(*source, *destination);
        });
        api.set_function("toggle_aim", [&run, &inventory](const int mount) {
            if (mount >= 1 && run.playing()) (void)inventory.toggleTurretTargetMode(static_cast<std::size_t>(mount - 1));
        });
        api.set_function("card", [&inventory, &ui](const sol::object& slot, sol::this_state state) -> sol::object {
            const auto address = slotOf(slot);
            const sol::object nothing = sol::make_object(state, sol::lua_nil);
            if (!address) return nothing;
            const auto card = [&](const auto& item) -> sol::object { return ui.itemCardModel(state, items::describe(item)); };
            return inventory.withItem(*address, card, nothing);
        });
        api.set_function("throw", [&run, &inventory](const sol::object& slot, const float x, const float y) {
            if (const auto address = slotOf(slot); address && inventory.hasItem(*address)) run.requests.thrown.push_back({*address, {x, y}});
        });
        api.set_function("buy", [&run](const int offer) {
            if (offer >= 1) run.requests.shop = ShopAction{.kind = ShopAction::Kind::Buy, .offer = static_cast<std::size_t>(offer - 1)};
        });
        api.set_function("repair", [&run] { run.requests.shop = ShopAction{.kind = ShopAction::Kind::Repair}; });
        api.set_function("reroll", [&run] { run.requests.shop = ShopAction{.kind = ShopAction::Kind::Reroll}; });
        api.set_function("next_wave", [&run] { run.requests.shop = ShopAction{.kind = ShopAction::Kind::Close}; });
        api.set_function("resume", [&run] { run.requests.menu = MenuAction::Resume; });
        api.set_function("restart", [&run] { run.requests.menu = MenuAction::Restart; });
        api.set_function("main_menu", [&run] { run.requests.menu = MenuAction::MainMenu; });
    }

    void removeRunApi(sol::state& lua) { lua["run"] = sol::lua_nil; }
}
