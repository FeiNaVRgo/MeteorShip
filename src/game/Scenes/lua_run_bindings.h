#ifndef METEORSHIP_LUA_RUN_BINDINGS_H
#define METEORSHIP_LUA_RUN_BINDINGS_H

// Lua's `run`, for the views' controllers while a run is on (UI_SCREENS.md):
//
//   run.buy(offer), run.repair(), run.reroll(), run.next_wave()   the shop
//   run.resume(), run.restart(), run.main_menu()                  pause and the run report
//   run.throw(slot, x, y)                                         out of the loadout
//       are asked for (RunRequests) and carried out at the start of the scene's next update
//   run.move(from, to), run.can_move(from, to), run.toggle_aim(mount), run.card(slot)
//       happen at once, and so do those of the reactor board but its buy_link() and buy_socket():
//   run.reactor.place(relic, q, r), take_out(relic), link(q, r, q2, r2), add_socket(q, r),
//       remove_socket(q, r), card(relic), show(shown)

//   run.map.show(shown), add(waypoint), set(index, waypoint), remove(index), colors, seen(x, y),
//       draw(g, view, style)   the map (lua_map_bindings.h)

#include <sol/forward.hpp>

#include "game/Run/CurrentRun.h"

namespace ms::screens {
    class Ui;
}

namespace ms::scenes {
    // What it is given must outlive it (removeRunApi).
    void installRunApi(sol::state& lua, run::CurrentRun& run, inventory::Inventory& inventory, screens::Ui& ui,
                       engine::World& world);
    void removeRunApi(sol::state& lua);
}

#endif //METEORSHIP_LUA_RUN_BINDINGS_H
