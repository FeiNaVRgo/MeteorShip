// Every event the game marks for Lua (MS_EVENT), known to the tests too. The program knows an
// event once some file names it (engine/Events/Event.h), and most of the files that raise them
// need a running game and aren't in the tests: without this, a pilot or an item that listens to
// one (on_scrap_picked_up) would load in the game and fail here. An event in one of these
// headers is found by itself; a new header, or a namespace of its own, is added below.

#include "TestFramework.h"

// Clang (and so CLion's clangd) can't parse reflection yet; the game is built by GCC
#if defined(__cpp_impl_reflection)
#include <meta>
#endif

#include "engine/Events/Event.h"
#include "game/Combat/CombatEvents.h"
#include "game/Drawing/ScriptAction.h"
#include "game/Enemies/EnemyEvents.h"
#include "game/Inventory/InventoryEvents.h"
#include "game/Run/RunEvents.h"
#include "game/Ship/ShipEvents.h"
#include "game/World/WorldEvents.h"

#if defined(__cpp_impl_reflection)
namespace {
    consteval bool isEvent(const std::meta::info member) {
        return std::meta::is_type(member) && !std::meta::is_type_alias(member) &&
               !std::meta::annotations_of_with_type(member, ^^ms::engine::EventMark).empty();
    }

    // names every event in the namespace, which is what puts it in the registry
    template<std::meta::info Namespace>
    int nameEvents() {
        int count = 0;
        static constexpr auto members =
            std::define_static_array(std::meta::members_of(Namespace, std::meta::access_context::unchecked()));
        template for (constexpr auto member : members) {
            if constexpr (isEvent(member)) {
                (void)ms::engine::eventType<typename [:member:]>();
                ++count;
            }
        }
        return count;
    }
}

TEST(the_tests_know_every_game_event) {
    using namespace ms;
    CHECK(nameEvents<^^combat>() > 0 && nameEvents<^^drawing>() > 0 && nameEvents<^^enemies>() > 0);
    CHECK(nameEvents<^^inventory>() > 0 && nameEvents<^^run>() > 0 && nameEvents<^^ship>() > 0);
    CHECK(nameEvents<^^world>() > 0);
    const auto& events = engine::EventRegistry::instance();
    for (const char* name : {"entity_damaged", "script_action", "enemy_spawned", "scrap_picked_up", "wave_started", "ability_used"}) {
        CHECK(events.find(name) != nullptr);
    }
    CHECK(events.find("") == nullptr && events.find("no_such_event") == nullptr);
}
#endif
