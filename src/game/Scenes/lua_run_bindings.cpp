// installRunApi: see lua_run_bindings.h
#include "game/Scenes/lua_run_bindings.h"
#include "game/Scenes/lua_map_bindings.h"

#include <optional>
#include <string>
#include <tuple>
#include <type_traits>

#include <sol/sol.hpp>

#include "engine/ECS/World.h"
#include "game/Inventory/Inventory.h"
#include "game/Items/ItemTypes.h"
#include "game/Screens/Ui.h"
#include "game/Ship/Traits.h"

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

    namespace {
        // a relic's card, as strong as the reactor makes it, with what it grew to on the ship
        sol::object relicCard(screens::Ui& ui, const sol::state_view lua, const run::CurrentRun& run, const inventory::Inventory& inventory,
                              engine::World& world, const inventory::Relic& relic) {
            const float strength = run.reactor.strengthOf(relic.getId(), run::originsOf(inventory));
            const auto* traits = world.getECS().tryGetComponent<ship::Traits>(run.player);
            const auto* given = traits ? traits->find(std::string(inventory::nameOf(inventory::ItemKind::Relic)) + ":" + relic.getId()) : nullptr;
            const auto info = items::ItemType<inventory::Relic>::describe(relic, strength, given ? given->growth : 0.f);
            return sol::make_object(lua, ui.itemCardModel(lua, info));
        }

        // run.reactor: the board, changed at once; each says whether it did anything
        void installReactorApi(sol::state& lua, sol::table& api, run::CurrentRun& run, const inventory::Inventory& inventory, screens::Ui& ui,
                               engine::World& world) {
            auto reactor = lua.create_table();
            const auto change = [&run](const bool changed) {
                if (changed) ++run.reactorChanges;
                return changed;
            };
            // a relic, by its id, into the socket at (q, r), or out of the one it is in
            reactor.set_function("place", [&run, change](const std::string& relic, const int q, const int r) {
                return run.playing() && change(run.reactor.place(relic, {q, r}));
            });
            reactor.set_function("take_out", [&run, change](const std::string& relic) {
                return run.playing() && change(run.reactor.takeOut(relic));
            });
            // a spare link between two neighbours, or the one there taken back
            reactor.set_function("link", [&run, change](const int q, const int r, const int otherQ, const int otherR) {
                return run.playing() && change(run.reactor.toggleLink({q, r}, {otherQ, otherR}));
            });
            reactor.set_function("add_socket", [&run, change](const int q, const int r) {
                return run.playing() && change(run.reactor.addSocket({q, r}));
            });
            reactor.set_function("remove_socket", [&run, change](const int q, const int r) {
                return run.playing() && change(run.reactor.removeSocket({q, r}));
            });
            // while the shop is open, at the start of the scene's next update
            reactor.set_function("buy_link", [&run] { run.requests.shop = ShopAction{.kind = ShopAction::Kind::Link}; });
            reactor.set_function("buy_socket", [&run] { run.requests.shop = ShopAction{.kind = ShopAction::Kind::Socket}; });
            // the board's own view, over the loadout
            reactor.set_function("show", [&run](const bool shown) { run.reactorOpen = shown && run.loadoutOpen; });
            reactor.set_function("card", [&run, &inventory, &ui, &world](const std::string& id, sol::this_state state) -> sol::object {
                for (const auto& relic : inventory.slots<inventory::Relic>()) {
                    if (relic && relic->getId() == id) return relicCard(ui, state, run, inventory, world, *relic);
                }
                return sol::make_object(state, sol::lua_nil);
            });
            api["reactor"] = reactor;
        }
    }

    void installRunApi(sol::state& lua, run::CurrentRun& run, inventory::Inventory& inventory, screens::Ui& ui,
                       engine::World& world) {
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
        api.set_function("card", [&run, &inventory, &ui, &world](const sol::object& slot, sol::this_state state) -> sol::object {
            const auto address = slotOf(slot);
            const sol::object nothing = sol::make_object(state, sol::lua_nil);
            if (!address) return nothing;
            const auto card = [&]<typename T>(const T& item) -> sol::object {
                if constexpr (std::is_same_v<T, inventory::Relic>) return relicCard(ui, state, run, inventory, world, item);
                else return ui.itemCardModel(state, items::describe(item));
            };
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
        installReactorApi(lua, api, run, inventory, ui, world);
        installMapApi(lua, api, run, world);
    }

    void removeRunApi(sol::state& lua) { lua["run"] = sol::lua_nil; }
}
