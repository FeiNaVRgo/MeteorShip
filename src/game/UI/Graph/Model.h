#ifndef METEORSHIP_GRAPH_MODEL_H
#define METEORSHIP_GRAPH_MODEL_H

// A view's model: the plain Lua table its ${bindings} read, and the game writes into.
//
// Only raw table reads and writes (lua_rawget / lua_rawset): no metamethods and no Lua
// calls, so they never raise a Lua error and cost next to nothing, even in a Debug build.
// Kept apart from drawing so the tests can use it.

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "game/UI/Graph/Node.h"

struct lua_State;

namespace ms::ui::graph {
    // Where bindings are looked up: the items of the Repeats being bound, innermost first,
    // then the model. Each is a table on the Lua stack.
    class Scope {
        lua_State* lua;
        std::vector<int> tables; // stack slots, the model first

    public:
        Scope(lua_State* lua, int model);

        [[nodiscard]] lua_State* state() const { return lua; }
        void enter(int item);
        void leave();
        // pushes the value at `path` (nil when any step of it is missing; '!' ignored)
        void push(const Path& path) const;
        // Lua's truth (not nil, not false), turned round by '!'
        [[nodiscard]] bool truthy(const Path& path) const;
        [[nodiscard]] double number(const Path& path, double fallback = 0.0) const;
        // the text with its bindings filled in (numbers as Lua writes them, nil as nothing)
        [[nodiscard]] std::string text(const Template& words) const;
        // a Lua list of texts (other values as text)
        [[nodiscard]] std::vector<std::string> texts(const Path& path) const;
    };

    // the value at stack slot `index` as text: "" for nil, 80.0 as 80, 0.25 as 0.25
    [[nodiscard]] std::string toText(lua_State* lua, int index);

    // Writes plain values into a Lua table with raw sets, reusing the tables under it, so
    // the game can refresh a model every frame without making garbage (the HUD's readings).
    // A writer for a table under another one keeps it on the Lua stack until it goes, so
    // use them innermost first, like scopes.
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
        // nil there: what is missing (visible="${key}" is false)
        void clear(std::string_view key) const;
        // a picture's number from 1 for <ImageView image="${key}">; 0 sets nil
        void handle(std::string_view key, int value) const;
        // the table under `key` (made if it isn't one) / item `index` of this list (from 1)
        [[nodiscard]] TableWriter table(std::string_view key) const;
        [[nodiscard]] TableWriter item(int index) const;
        // a list `count` long: the items after it are taken out
        void resize(int count) const;
    };
}

#endif //METEORSHIP_GRAPH_MODEL_H
