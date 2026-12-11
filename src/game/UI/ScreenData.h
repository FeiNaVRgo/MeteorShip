#ifndef METEORSHIP_SCREENDATA_H
#define METEORSHIP_SCREENDATA_H

// Reading a screen's {bindings} out of the Lua table its script made (UI_SCREENS.md).
//
// Only raw table reads (lua_rawget), no metamethods and no Lua calls, so a read never
// raises a Lua error and costs next to nothing, even in a Debug build: the data is plain
// tables of strings, numbers, booleans and lists. Kept apart from the drawing (no
// Nuklear here) so the tests can use it.

#include <functional>
#include <span>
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
        // the colour, or its name or #rrggbb in the data (the file's colour when that isn't one)
        [[nodiscard]] nk_color color(const layout::Color& color) const;
        [[nodiscard]] bool flag(const layout::Flag& flag) const;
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

    // Where a row stack puts its elements, from their widths and the room after each (the
    // last one's is not used): `x` is where the stack starts (Left), its middle (Center,
    // rounded to a whole pixel) or where it ends (Right). The sums run in the same order as
    // the C++ HUD's did, so the pixels come out the same.
    [[nodiscard]] std::vector<float> rowPositions(std::span<const float> widths, std::span<const float> gaps, layout::Align align,
                                                  float x);

    // Writes plain values into a Lua table with raw sets, reusing the tables under it, so
    // the game can refresh a screen's data every frame without making garbage (the HUD's
    // readings). A writer for a table under another one keeps it on the Lua stack until it
    // goes, so use them innermost first, like scopes.
    class TableWriter {
        lua_State* lua;
        int slot;
        bool owns;

        TableWriter(lua_State* lua, int slot, bool owns) : lua(lua), slot(slot), owns(owns) {}
        void pushKey(std::string_view key) const;

    public:
        // the table at stack slot `slot` (an absolute index), left there when the writer goes
        TableWriter(lua_State* lua, int slot) : TableWriter(lua, slot, false) {}
        ~TableWriter();
        TableWriter(const TableWriter&) = delete;
        TableWriter& operator=(const TableWriter&) = delete;
        TableWriter(TableWriter&& other) noexcept : lua(other.lua), slot(other.slot), owns(other.owns) { other.owns = false; }

        void number(std::string_view key, double value) const;
        void integer(std::string_view key, long long value) const;
        void boolean(std::string_view key, bool value) const;
        void text(std::string_view key, std::string_view value) const;
        // nil there: what is missing (if="key" is false)
        void clear(std::string_view key) const;
        // a number from 1, for a sprite handed out this frame (none: nil)
        void handle(std::string_view key, int value) const;
        // the table under `key` (made if it isn't one) / item `index` of this list (from 1)
        [[nodiscard]] TableWriter table(std::string_view key) const;
        [[nodiscard]] TableWriter item(int index) const;
        // a list `count` long: the items after it are taken out
        void resize(int count) const;
    };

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
    //    row or the data). if= is left out (it is often nil on purpose), and so is
    //    whatever if= hides right now.
    [[nodiscard]] std::vector<std::string> problems(const layout::Screen& screen, lua_State* lua, int data, int actions);
}

#endif //METEORSHIP_SCREENDATA_H
