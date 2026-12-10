#ifndef METEORSHIP_SCREENDATA_H
#define METEORSHIP_SCREENDATA_H

// Reading a screen's {bindings} out of the Lua table its script made (UI_SCREENS.md).
//
// Only raw table reads (lua_rawget), no metamethods and no Lua calls, so a read never
// raises a Lua error and costs next to nothing, even in a Debug build: the data is plain
// tables of strings, numbers, booleans and lists. Kept apart from the drawing (no
// Nuklear here) so the tests can use it.

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "game/UI/Layout.h"

struct lua_State;

namespace ms::ui::screen {
    // Where bindings are looked up while a screen is drawn: the rows of the lists being
    // drawn, innermost first, then the screen's data. Each is a table on the Lua stack.
    class Scope {
        lua_State* lua;
        std::vector<int> tables; // stack slots, the data first

    public:
        // the data table is at stack slot `data` (an absolute index)
        Scope(lua_State* lua, int data);

        [[nodiscard]] lua_State* state() const { return lua; }
        // a list row at stack slot `row` is looked in first until leave()
        void enter(int row);
        void leave();
        // the innermost list row's slot; 0 outside lists
        [[nodiscard]] int row() const;

        // pushes the value at `path` (nil when any step of it is missing; negation ignored)
        void push(const layout::Path& path) const;
        // Lua's truth (not nil, not false), turned round by '!'
        [[nodiscard]] bool truthy(const layout::Path& path) const;
        [[nodiscard]] double number(const layout::Path& path, double fallback = 0.0) const;
        [[nodiscard]] float number(const layout::Number& number) const;
        // the text with its bindings filled in: numbers as Lua writes them (1, 0.25),
        // nil as nothing
        [[nodiscard]] std::string text(const layout::Template& words) const;
        // a Lua list of texts (other values as text)
        [[nodiscard]] std::vector<std::string> texts(const layout::Path& path) const;
    };

    // `each` once for every item of the list at `list` that is a table, with the item
    // entered as the innermost row; items that aren't tables are passed over
    void forEachRow(Scope& scope, const layout::Path& list, const std::function<void()>& each);

    // the value at stack slot `index` as text: "" for nil, numbers as Lua writes them
    [[nodiscard]] std::string toText(lua_State* lua, int index);

    // The height of a panel's rows as Nuklear lays them out: each row with the spacing
    // after it (the last one too), `padding` above and below. Lists count their items;
    // what is left out by if= counts nothing.
    [[nodiscard]] float rowsHeight(const std::vector<layout::Node>& rows, Scope& scope, float spacing);
    [[nodiscard]] float panelHeight(const layout::Node& panel, Scope& scope, float padding, float spacing);

    // What doesn't fit between a layout and its script, each as a sentence:
    //  - an action a control sends that `actions` (the script's actions table, at stack
    //    slot `actions`, or 0 for none) has no function for,
    //  - a function in `actions` no control sends,
    //  - a binding whose first name isn't in the data (or, inside a list, in its first
    //    row or the data). if= is left out: it is often nil on purpose.
    [[nodiscard]] std::vector<std::string> problems(const layout::Screen& screen, lua_State* lua, int data, int actions);
}

#endif //METEORSHIP_SCREENDATA_H
