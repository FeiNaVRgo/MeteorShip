#include "game/UI/ScreenData.h"

#include <algorithm>
#include <cstdio>
#include <format>
#include <string>

#include <lua.hpp>

namespace ms::ui::screen {
    namespace {
        // a key of all digits is a list index ("lines.1.label")
        void pushKey(lua_State* lua, const std::string& key) {
            if (!key.empty() && std::ranges::all_of(key, [](const char c) { return c >= '0' && c <= '9'; }) && key.size() < 16) {
                lua_pushinteger(lua, static_cast<lua_Integer>(std::stoll(key)));
            } else {
                lua_pushlstring(lua, key.data(), key.size());
            }
        }

        bool has(const Scope& scope, const std::string& key) {
            scope.push(layout::Path{{key}, false});
            const bool found = !lua_isnil(scope.state(), -1);
            lua_pop(scope.state(), 1);
            return found;
        }

        // the bindings a node shows or sends (not its if=, which may be nil on purpose)
        std::vector<const layout::Path*> pathsOf(const layout::Node& node) {
            std::vector<const layout::Path*> paths;
            const auto words = [&](const layout::Template& text) {
                for (const auto& part : text.parts) {
                    if (part.path) paths.push_back(&*part.path);
                }
            };
            words(node.text);
            if (node.arg) words(*node.arg);
            for (const auto* path : {&node.value, &node.options, &node.enabled, &node.bind}) {
                if (*path) paths.push_back(&**path);
            }
            for (const auto* number : {&node.min, &node.max, &node.step}) {
                if (number->path) paths.push_back(&*number->path);
            }
            return paths;
        }

        void checkBindings(const std::vector<layout::Node>& nodes, Scope& scope, const bool checkable, const std::string& where,
                           std::vector<std::string>& out) {
            for (const auto& node : nodes) {
                if (checkable) {
                    for (const auto* path : pathsOf(node)) {
                        if (has(scope, path->keys.front())) continue;
                        auto problem = std::format("line {}: <{}> shows {{{}}}, but '{}' is not in {}", node.line, node.element,
                                                   path->text(), path->keys.front(), where);
                        if (std::ranges::find(out, problem) == out.end()) out.push_back(std::move(problem));
                    }
                }
                if (node.kind != layout::Kind::List || !node.bind) {
                    checkBindings(node.children, scope, checkable, where, out);
                    continue;
                }
                // a list's rows are checked against its first item, if it has one
                bool first = true;
                bool checked = false;
                forEachRow(scope, *node.bind, [&] {
                    if (!first) return;
                    first = false;
                    checked = true;
                    checkBindings(node.children, scope, checkable,
                                  std::format("the first item of {} nor the data", node.bind->text()), out);
                });
                if (!checked) checkBindings(node.children, scope, false, where, out);
            }
        }
    }

    Scope::Scope(lua_State* lua, const int data) : lua(lua), tables{data} {}

    void Scope::enter(const int row) { tables.push_back(row); }

    void Scope::leave() {
        if (tables.size() > 1) tables.pop_back();
    }

    int Scope::row() const { return tables.size() > 1 ? tables.back() : 0; }

    void Scope::push(const layout::Path& path) const {
        lua_checkstack(lua, 4);
        if (path.keys.empty()) {
            lua_pushnil(lua);
            return;
        }
        bool found = false;
        for (auto table = tables.rbegin(); table != tables.rend(); ++table) {
            pushKey(lua, path.keys.front());
            lua_rawget(lua, *table);
            if (!lua_isnil(lua, -1)) {
                found = true;
                break;
            }
            lua_pop(lua, 1);
        }
        if (!found) {
            lua_pushnil(lua);
            return;
        }
        for (std::size_t i = 1; i < path.keys.size(); ++i) {
            if (lua_type(lua, -1) != LUA_TTABLE) {
                lua_pop(lua, 1);
                lua_pushnil(lua);
                return;
            }
            pushKey(lua, path.keys[i]);
            lua_rawget(lua, -2);
            lua_remove(lua, -2);
        }
    }

    bool Scope::truthy(const layout::Path& path) const {
        push(path);
        const bool value = lua_toboolean(lua, -1) != 0;
        lua_pop(lua, 1);
        return path.negated ? !value : value;
    }

    double Scope::number(const layout::Path& path, const double fallback) const {
        push(path);
        int isNumber = 0;
        const double value = lua_tonumberx(lua, -1, &isNumber);
        lua_pop(lua, 1);
        return isNumber ? value : fallback;
    }

    float Scope::number(const layout::Number& number) const {
        return number.path ? static_cast<float>(this->number(*number.path, number.value)) : number.value;
    }

    std::string Scope::text(const layout::Template& words) const {
        std::string result;
        for (const auto& part : words.parts) {
            result += part.literal;
            if (!part.path) continue;
            push(*part.path);
            result += toText(lua, -1);
            lua_pop(lua, 1);
        }
        return result;
    }

    std::vector<std::string> Scope::texts(const layout::Path& path) const {
        std::vector<std::string> result;
        push(path);
        if (lua_type(lua, -1) == LUA_TTABLE) {
            const auto count = static_cast<lua_Integer>(lua_rawlen(lua, -1));
            result.reserve(static_cast<std::size_t>(count));
            for (lua_Integer index = 1; index <= count; ++index) {
                lua_rawgeti(lua, -1, index);
                result.push_back(toText(lua, -1));
                lua_pop(lua, 1);
            }
        }
        lua_pop(lua, 1);
        return result;
    }

    void forEachRow(Scope& scope, const layout::Path& list, const std::function<void()>& each) {
        lua_State* lua = scope.state();
        const int top = lua_gettop(lua);
        scope.push(list);
        if (lua_type(lua, -1) == LUA_TTABLE) {
            const int items = lua_gettop(lua);
            const auto count = static_cast<lua_Integer>(lua_rawlen(lua, items));
            for (lua_Integer index = 1; index <= count; ++index) {
                lua_rawgeti(lua, items, index);
                if (lua_type(lua, -1) == LUA_TTABLE) {
                    scope.enter(lua_gettop(lua));
                    each();
                    scope.leave();
                }
                lua_settop(lua, items);
            }
        }
        lua_settop(lua, top);
    }

    std::string toText(lua_State* lua, const int index) {
        switch (lua_type(lua, index)) {
            case LUA_TNIL: return {};
            case LUA_TBOOLEAN: return lua_toboolean(lua, index) ? "true" : "false";
            case LUA_TNUMBER: {
                if (lua_isinteger(lua, index)) return std::to_string(lua_tointeger(lua, index));
                // like Lua's own %.14g, without the ".0" it puts on whole numbers
                char buffer[32];
                std::snprintf(buffer, sizeof buffer, "%.14g", static_cast<double>(lua_tonumber(lua, index)));
                return buffer;
            }
            case LUA_TSTRING: {
                std::size_t length = 0;
                const char* text = lua_tolstring(lua, index, &length);
                return {text, length};
            }
            default: return std::format("[{}]", lua_typename(lua, lua_type(lua, index)));
        }
    }

    float rowsHeight(const std::vector<layout::Node>& rows, Scope& scope, const float spacing) {
        float total = 0.f;
        for (const auto& node : rows) {
            if (node.condition && !scope.truthy(*node.condition)) continue;
            if (node.kind == layout::Kind::List) {
                if (node.bind) forEachRow(scope, *node.bind, [&] { total += rowsHeight(node.children, scope, spacing); });
                continue;
            }
            total += node.height.value_or(layout::usualHeight(node)) + spacing;
        }
        return total;
    }

    float panelHeight(const layout::Node& panel, Scope& scope, const float padding, const float spacing) {
        return 2.f * padding + rowsHeight(panel.children, scope, spacing);
    }

    std::vector<std::string> problems(const layout::Screen& screen, lua_State* lua, const int data, const int actions) {
        std::vector<std::string> out;
        const int top = lua_gettop(lua);
        const auto sent = layout::actions(screen);
        const bool haveActions = actions != 0 && lua_type(lua, actions) == LUA_TTABLE;
        for (const auto& action : sent) {
            bool defined = false;
            if (haveActions) {
                lua_pushlstring(lua, action.data(), action.size());
                lua_rawget(lua, actions);
                defined = lua_type(lua, -1) == LUA_TFUNCTION;
                lua_pop(lua, 1);
            }
            if (!defined) out.push_back(std::format("a control sends action \"{}\", but the script's actions has no {} function", action, action));
        }
        if (haveActions) {
            std::vector<std::string> unused;
            lua_pushnil(lua);
            while (lua_next(lua, actions) != 0) {
                if (lua_type(lua, -2) == LUA_TSTRING) {
                    std::size_t length = 0;
                    const char* key = lua_tolstring(lua, -2, &length);
                    const std::string name(key, length);
                    if (std::ranges::find(sent, name) == sent.end()) unused.push_back(name);
                }
                lua_pop(lua, 1);
            }
            std::ranges::sort(unused);
            for (const auto& name : unused) {
                out.push_back(std::format("actions.{} is never sent: no control has action=\"{}\"", name, name));
            }
        }
        if (lua_type(lua, data) == LUA_TTABLE) {
            Scope scope(lua, data);
            checkBindings(screen.nodes, scope, true, "the data", out);
        }
        lua_settop(lua, top);
        return out;
    }
}
