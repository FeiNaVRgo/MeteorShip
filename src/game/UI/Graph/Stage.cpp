#include "game/UI/Graph/Stage.h"

#include <algorithm>
#include <exception>
#include <format>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

#include <lua.hpp>
#include <sol/sol.hpp>

#include "engine/Utility/DataPath.h"
#include "engine/Utility/Log.h"
#include "game/UI/Graph/Graphics.h"
#include "game/UI/Graph/Layout.h"
#include "game/UI/Graph/Model.h"
#include "game/UI/Graph/Paint.h"

namespace ms::ui::graph {
    struct Stage::View {
        ViewId id = 0;
        std::string name;
        bool closed = false;
        // the files its nodes were made from (its own and what it includes), with their versions
        std::vector<std::pair<std::string, std::uint64_t>> sources;
        std::uint64_t builtSheet = 0; // the stylesheet version they were styled with
        std::unique_ptr<Node> root;
        std::string controller;
        sol::table model;             // what its bindings read; kept when it is made anew
        sol::table self;              // its controller: the definition's functions, fx:id nodes, model
        sol::table definition;        // ui.controllers[controller] as it was when it was made
        sol::protected_function updateHook;
    };

    struct Stage::Pending {
        NodeRef target;
        Event event = Event::Action;
        std::optional<double> number;
        std::optional<bool> truth;
        std::optional<std::string> text;
        sf::Vector2f at;
        sol::object payload; // a drag's, for its events
    };

    // drag and drop, as in JavaFX: pressed on a node whose onDragDetected (or a parent's) is
    // asked once the mouse has moved a few pixels; what it returns is the payload, then the
    // drop targets (nodes with onDragOver) hear onDragEntered / onDragOver / onDragExited, the
    // one let go over onDragDropped (true: it took it), and the source onDragDone
    struct Stage::Drag {
        NodeRef source;
        sf::Vector2f pressedAt;
        bool asked = false;   // onDragDetected queued
        bool started = false; // it gave a payload
        sol::object payload;
        // what follows the mouse: a picture in a framed box
        std::variant<int, std::string> image = 0;
        nk_color border = draw::Cyan;
        nk_color fill = draw::SlotFill;
        NodeRef over; // the drop target the mouse is over
    };

    namespace {
        constexpr float CheckEvery = 0.5f;
        constexpr float ScrollStep = 32.f;

        bool validName(const std::string_view name) {
            return !name.empty() && std::ranges::all_of(name, [](const char c) {
                return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
            });
        }

        std::filesystem::file_time_type writtenAt(const std::filesystem::path& file) {
            std::error_code error;
            const auto time = std::filesystem::last_write_time(file, error);
            return error ? std::filesystem::file_time_type{} : time;
        }

        std::optional<std::string> slurp(const std::filesystem::path& file) {
            std::ifstream in(file, std::ios::binary);
            if (!in) return std::nullopt;
            return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        }

        void logOnce(const std::string& message, const bool error = true) {
            if (!engine::logging::once(message)) return;
            if (error) engine::logging::error("{}", message);
            else engine::logging::warn("{}", message);
        }

        void report(const std::string_view view, const std::string_view what, const sol::protected_function_result& result) {
            const sol::error error = result;
            logOnce(std::format("UI view '{}': {} failed: {}", view, what, error.what()));
        }

        bool inside(const Node& node, const sf::Vector2f p) {
            return p.x >= node.x && p.y >= node.y && p.x < node.x + node.width && p.y < node.y + node.height;
        }

        bool insideRect(const struct nk_rect r, const sf::Vector2f p) {
            return p.x >= r.x && p.y >= r.y && p.x < r.x + r.w && p.y < r.y + r.h;
        }

        // the node takes the mouse: a control, something with a handler, or a box you can see
        bool takesPointer(const Node& node) {
            switch (node.kind) {
                case Kind::Button:
                case Kind::ToggleButton:
                case Kind::CheckBox:
                case Kind::Slider:
                case Kind::ComboBox:
                case Kind::ScrollPane: return true;
                default: break;
            }
            for (std::size_t i = 0; i < EventCount; ++i) {
                if (static_cast<Event>(i) != Event::Draw && !node.handlers[i].empty()) return true;
            }
            return node.color(Prop::Background).a > 0 || static_cast<Look>(node.choice(Prop::Look)) == Look::Glass;
        }

        Node* pickNode(Node& node, const sf::Vector2f p) {
            if (!node.shown() || node.flag(Prop::MouseTransparent)) return nullptr;
            const bool repeat = node.kind == Kind::Repeat;
            const bool in = !repeat && inside(node, p);
            const bool clips = node.kind == Kind::ScrollPane || node.kind == Kind::Canvas || node.flag(Prop::Clip);
            if (clips && !in) return nullptr;
            for (auto child = node.children.rbegin(); child != node.children.rend(); ++child) {
                if (auto* hit = pickNode(**child, p)) return hit;
            }
            return in && takesPointer(node) ? &node : nullptr;
        }

        bool hasHandler(const Node& node, const Event event) { return !node.handlers[static_cast<std::size_t>(event)].empty(); }

        // ---- bindings: a value from the model onto a node ----

        Value valueFromLua(lua_State* lua, const int index, const ValueType type, Binding& binding) {
            switch (lua_type(lua, index)) {
                case LUA_TNIL: return {};
                case LUA_TBOOLEAN:
                    if (type == ValueType::Boolean) return Value{lua_toboolean(lua, index) != 0};
                    return {};
                case LUA_TNUMBER: {
                    const auto number = static_cast<float>(lua_tonumber(lua, index));
                    if (type == ValueType::Number) return Value{number};
                    if (type == ValueType::Insets) return Value{Insets{number, number, number, number}};
                    if (type == ValueType::Boolean) return Value{number != 0.f};
                    return {};
                }
                case LUA_TSTRING: {
                    std::size_t length = 0;
                    const char* text = lua_tolstring(lua, index, &length);
                    const std::string_view words(text, length);
                    // a colour's name bound every frame: read once while it stays the same
                    if (words != binding.lastText) {
                        binding.lastText = words;
                        binding.lastValue = parseValue(type, words).value_or(Value{});
                    }
                    return binding.lastValue;
                }
                default: return {};
            }
        }

        void apply(Node& node, Binding& binding, const Scope& scope) {
            lua_State* lua = scope.state();
            const auto* single = binding.source.single();
            if (const auto* prop = std::get_if<Prop>(&binding.target)) {
                const auto type = info(*prop).type;
                Value value;
                if (type == ValueType::Boolean && single) {
                    value = Value{scope.truthy(*single)};
                } else if (single) {
                    scope.push(*single);
                    value = valueFromLua(lua, -1, type, binding);
                    lua_pop(lua, 1);
                } else {
                    auto words = scope.text(binding.source);
                    if (words != binding.lastText) {
                        binding.lastValue = parseValue(type, words).value_or(Value{});
                        binding.lastText = std::move(words);
                    }
                    value = binding.lastValue;
                }
                const bool wasDisabled = node.flag(Prop::Disable);
                node.set[static_cast<std::size_t>(*prop)] = std::move(value);
                // :disabled reaches everything in it
                if (*prop == Prop::Disable && node.flag(Prop::Disable) != wasDisabled) node.restyle();
                return;
            }
            switch (std::get<Field>(binding.target)) {
                case Field::Text: {
                    // a text field shows the model's text when that changes, and keeps what is
                    // typed into it meanwhile
                    if (node.kind == Kind::TextField) {
                        auto words = scope.text(binding.source);
                        if (words != binding.lastText) {
                            node.text = words;
                            binding.lastText = std::move(words);
                        }
                        return;
                    }
                    // a plain ${name} is read straight from Lua; only a changed text is stored
                    if (single && !single->negated) {
                        scope.push(*single);
                        if (lua_type(lua, -1) == LUA_TSTRING) {
                            std::size_t length = 0;
                            const char* text = lua_tolstring(lua, -1, &length);
                            if (std::string_view(text, length) != node.text) node.text.assign(text, length);
                        } else {
                            auto words = toText(lua, -1);
                            if (words != node.text) node.text = std::move(words);
                        }
                        lua_pop(lua, 1);
                    } else {
                        auto words = scope.text(binding.source);
                        if (words != node.text) node.text = std::move(words);
                    }
                    return;
                }
                case Field::Value:
                    if (single) node.value = scope.number(*single, node.value);
                    return;
                case Field::Selected:
                    if (single) {
                        const bool selected = scope.truthy(*single);
                        if (selected != node.selected) node.styleDirty = true;
                        node.selected = selected;
                    }
                    return;
                case Field::Items:
                    if (single) node.items = scope.texts(*single);
                    return;
                case Field::Tooltip: node.tooltip = scope.text(binding.source); return;
                case Field::StyleClass: {
                    auto words = scope.text(binding.source);
                    if (words == binding.lastText) return;
                    // the kind's own class, then these
                    node.classes.clear();
                    if (const auto own = kindClass(node.kind); !own.empty()) node.classes.emplace_back(own);
                    std::string_view rest = words;
                    while (!rest.empty()) {
                        const auto start = rest.find_first_not_of(" \t,");
                        if (start == std::string_view::npos) break;
                        rest = rest.substr(start);
                        const auto end = rest.find_first_of(" \t,");
                        node.classes.emplace_back(rest.substr(0, end));
                        if (end == std::string_view::npos) break;
                        rest = rest.substr(end);
                    }
                    binding.lastText = std::move(words);
                    node.restyle();
                    return;
                }
                case Field::Image:
                    if (!single) return;
                    scope.push(*single);
                    if (lua_type(lua, -1) == LUA_TNUMBER) node.image = static_cast<int>(lua_tointeger(lua, -1));
                    else if (lua_type(lua, -1) == LUA_TSTRING) node.image = std::string(lua_tostring(lua, -1));
                    else node.image = 0;
                    lua_pop(lua, 1);
                    return;
            }
        }

        void bindNode(Node& node, Scope& scope);

        // a Repeat's copies made to match its list, then bound to their items
        void bindRepeat(Node& repeat, Scope& scope) {
            lua_State* lua = scope.state();
            const int top = lua_gettop(lua);
            scope.push(*repeat.repeatItems);
            const int list = lua_gettop(lua);
            const auto count = lua_type(lua, list) == LUA_TTABLE ? static_cast<std::size_t>(lua_rawlen(lua, list)) : 0;
            const auto each = std::max<std::size_t>(1, repeat.repeatTemplate.size());
            const auto wanted = repeat.repeatTemplate.empty() ? 0 : count * each;
            if (repeat.children.size() > wanted) repeat.children.resize(wanted);
            while (repeat.children.size() < wanted) {
                const auto item = repeat.children.size() / each;
                auto copy = clone(*repeat.repeatTemplate[repeat.children.size() % each]);
                copy->parent = &repeat;
                copy->repeatIndex = static_cast<int>(item) + 1;
                repeat.children.push_back(std::move(copy));
            }
            for (std::size_t item = 0; item < count; ++item) {
                lua_rawgeti(lua, list, static_cast<lua_Integer>(item) + 1);
                const bool table = lua_type(lua, -1) == LUA_TTABLE;
                if (table) scope.enter(lua_gettop(lua));
                for (std::size_t j = 0; j < each && item * each + j < repeat.children.size(); ++j) {
                    bindNode(*repeat.children[item * each + j], scope);
                }
                if (table) scope.leave();
                lua_settop(lua, list);
            }
            lua_settop(lua, top);
        }

        bool targets(const Binding& binding, const Prop prop) {
            const auto* target = std::get_if<Prop>(&binding.target);
            return target && *target == prop;
        }

        void bindNode(Node& node, Scope& scope) {
            // whether it shows first: what is hidden isn't bound (nor laid out, nor drawn) until it shows
            for (auto& binding : node.bindings) {
                if (targets(binding, Prop::Visible)) apply(node, binding, scope);
            }
            if (!node.shown()) return;
            for (auto& binding : node.bindings) {
                if (!targets(binding, Prop::Visible)) apply(node, binding, scope);
            }
            if (node.kind == Kind::Repeat) {
                if (node.repeatItems) bindRepeat(node, scope);
                return;
            }
            for (auto& child : node.children) bindNode(*child, scope);
        }

        void assignIds(Node& node, sol::table& self) {
            if (!node.id.empty()) self[node.id] = NodeRef(node);
            if (node.kind == Kind::Repeat) return; // its copies come and go
            for (auto& child : node.children) assignIds(*child, self);
        }

        // what an <Include> brought in stands for that <Include>'s line in the view's own file
        void standFor(Node& node, const int viewLine) {
            node.viewLine = viewLine;
            for (auto& child : node.children) standFor(*child, viewLine);
            for (auto& child : node.repeatTemplate) standFor(*child, viewLine);
        }

        bool anyHandler(const Node& node) {
            for (std::size_t i = 0; i < EventCount; ++i) {
                if (!node.handlers[i].empty()) return true;
            }
            return std::ranges::any_of(node.children, [](const auto& child) { return anyHandler(*child); }) ||
                   std::ranges::any_of(node.repeatTemplate, [](const auto& child) { return anyHandler(*child); });
        }
    }

    Stage::Stage(const Toolkit& toolkit, std::string folder) : toolkit(toolkit), folder(std::move(folder)) {}

    Stage::~Stage() = default;

    void Stage::setLua(sol::state& state) { lua = &state; }

    // ---- files ----

    bool Stage::read(const std::string& name, Entry& entry) {
        const auto shown = folder + "/" + name + ".xml";
        entry.written = writtenAt(entry.file);
        const auto xml = entry.text ? entry.text : slurp(entry.file);
        if (!xml) {
            engine::logging::error("UI view '{}': no file {}", name, shown);
            return false;
        }
        // the editor's text (useText): the editor shows its problems itself, as it is typed
        const bool quiet = entry.text.has_value();
        auto view = parseView(*xml, name);
        if (!view) {
            if (!quiet) engine::logging::error("UI view {}: {}{}", shown, view.error(), entry.view ? " (the last version that worked stays)" : "");
            return false;
        }
        if (!quiet) {
            for (const auto& warning : view->warnings) engine::logging::warn("UI view {}: {}", shown, warning);
            if (entry.view) engine::logging::info("UI view {} read again", shown);
        }
        entry.view = std::make_shared<const ViewFile>(std::move(*view));
        ++entry.version;
        ++changes;
        return true;
    }

    Stage::Entry* Stage::entry(const std::string_view name, std::optional<std::string> text) {
        auto found = entries.find(name);
        if (found == entries.end()) {
            Entry fresh;
            fresh.text = std::move(text);
            if (validName(name)) {
                try {
                    fresh.file = engine::utility::modDataPath(folder + "/" + std::string(name) + ".xml");
                } catch (const std::exception& error) {
                    engine::logging::error("UI view '{}': {}", name, error.what());
                }
            } else {
                engine::logging::error("UI view '{}': a view's name is letters, digits and _", name);
            }
            found = entries.emplace(std::string(name), std::move(fresh)).first;
            if (!found->second.file.empty() || found->second.text) (void)read(found->first, found->second);
        }
        return &found->second;
    }

    void Stage::readStyle() {
        const auto shown = folder + "/style.css";
        if (styleEntry.file.empty()) styleEntry.file = engine::utility::dataPath(shown);
        styleEntry.written = writtenAt(styleEntry.file);
        const auto css = slurp(styleEntry.file);
        if (!css) {
            logOnce(std::format("UI: no stylesheet {}; views are drawn without one", shown));
            sheet = {};
        } else {
            std::vector<std::string> warnings;
            sheet = parseStylesheet(*css, warnings);
            for (const auto& warning : warnings) engine::logging::warn("UI stylesheet {}: {}", shown, warning);
            if (styleEntry.version > 0) engine::logging::info("UI stylesheet {} read again", shown);
        }
        ++styleEntry.version;
        ++changes;
        sheetVersion = styleEntry.version;
    }

    void Stage::poll(const float seconds) {
        sinceCheck += seconds;
        if (sinceCheck < CheckEvery) return;
        sinceCheck = 0.f;
        for (auto& [name, entry] : entries) {
            if (!entry.file.empty() && !entry.text && writtenAt(entry.file) != entry.written) (void)read(name, entry);
        }
        if (styleEntry.version > 0 && writtenAt(styleEntry.file) != styleEntry.written) readStyle();
    }

    void Stage::reloadAll() {
        for (auto& [name, entry] : entries) {
            if (!entry.file.empty()) (void)read(name, entry);
        }
        readStyle();
        for (auto& view : views) view->sources.clear();
    }

    bool Stage::useText(const std::string_view name, std::string xml) {
        auto* file = entry(name, xml);
        if (!file->text || *file->text != xml) {
            file->text = std::move(xml);
            return read(std::string(name), *file);
        }
        return file->view != nullptr;
    }

    void Stage::useFile(const std::string_view name) {
        const auto found = entries.find(name);
        if (found == entries.end() || !found->second.text) return;
        found->second.text.reset();
        if (!found->second.file.empty()) (void)read(found->first, found->second);
    }

    // ---- views ----

    Stage::ViewId Stage::show(const std::string_view name) {
        if (!lua) return 0;
        auto view = std::make_unique<View>();
        view->id = nextId++;
        view->name = name;
        view->model = lua->create_table();
        const auto id = view->id;
        views.push_back(std::move(view));
        return id;
    }

    void Stage::hide(const ViewId id) {
        for (auto& view : views) {
            if (view->id != id || view->closed) continue;
            // it goes at the next safe moment (collect): its own Lua may be running now (an
            // update or a handler that changed the scene, an onDraw), so nothing of it is
            // destroyed here
            view->closed = true;
        }
    }

    sol::table Stage::model(const ViewId id) {
        for (auto& view : views) {
            if (view->id == id && !view->closed) return view->model;
        }
        return {};
    }

    const Node* Stage::root(const ViewId id) const {
        for (const auto& view : views) {
            if (view->id == id && !view->closed) return view->root.get();
        }
        return nullptr;
    }

    void Stage::collect() {
        // a closed view's nodes go here: whatever held them (Lua, the mouse) finds them gone
        std::erase_if(views, [](const std::unique_ptr<View>& view) { return view->closed; });
    }

    bool Stage::redefined(const View& view) const {
        lua_State* state = lua->lua_state();
        const int top = lua_gettop(state);
        lua_rawgeti(state, LUA_REGISTRYINDEX, LUA_RIDX_GLOBALS);
        lua_pushliteral(state, "ui");
        lua_rawget(state, -2);
        if (lua_type(state, -1) == LUA_TTABLE) {
            lua_pushliteral(state, "controllers");
            lua_rawget(state, -2);
            if (lua_type(state, -1) == LUA_TTABLE) {
                lua_pushlstring(state, view.controller.data(), view.controller.size());
                lua_rawget(state, -2);
            } else {
                lua_pushnil(state);
            }
        } else {
            lua_pushnil(state);
        }
        bool changed;
        if (view.definition.valid()) {
            view.definition.push(state);
            changed = lua_rawequal(state, -1, -2) == 0;
        } else {
            changed = !lua_isnil(state, -1);
        }
        lua_settop(state, top);
        return changed;
    }

    bool Stage::outdated(const View& view) {
        if (view.sources.empty()) return true;
        for (const auto& [name, version] : view.sources) {
            const auto* file = entry(name);
            if ((file ? file->version : 0) != version) return true;
        }
        return false;
    }

    void Stage::expand(Node& node, View& view, const int depth) {
        const auto replace = [&](std::vector<std::unique_ptr<Node>>& list, Node* parent) {
            for (auto& child : list) {
                if (child->kind != Kind::Include) continue;
                const auto* file = entry(child->includeSource);
                view.sources.emplace_back(child->includeSource, file ? file->version : 0);
                if (!file || !file->view || depth > 8) {
                    if (depth > 8) logOnce(std::format("UI view '{}': <Include source=\"{}\"> includes itself", view.name, child->includeSource));
                    child->kind = Kind::Pane; // nothing there
                    continue;
                }
                // the included view's nodes, with what the <Include> itself sets on top
                auto included = clone(*file->view->root);
                included->parent = parent;
                standFor(*included, child->viewLine);
                for (std::size_t i = 0; i < PropCount; ++i) {
                    if (!std::holds_alternative<std::monostate>(child->set[i])) included->set[i] = child->set[i];
                }
                if (!child->id.empty()) included->id = child->id;
                for (const auto& name : child->classes) included->addClass(name);
                included->bindings.insert(included->bindings.end(), child->bindings.begin(), child->bindings.end());
                for (std::size_t i = 0; i < EventCount; ++i) {
                    if (!child->handlers[i].empty()) included->handlers[i] = child->handlers[i];
                }
                included->repeatIndex = child->repeatIndex;
                child = std::move(included);
                expand(*child, view, depth + 1);
            }
        };
        replace(node.children, &node);
        replace(node.repeatTemplate, &node);
        for (auto& child : node.children) {
            if (child->kind != Kind::Include) expand(*child, view, depth);
        }
        for (auto& child : node.repeatTemplate) {
            if (child->kind != Kind::Include) expand(*child, view, depth);
        }
    }

    void Stage::build(View& view) {
        const auto* file = entry(view.name);
        if (hovered.get() || pressed.get() || combo.get() || focused.get()) {
            // what the mouse held in the old nodes lets go
            hover(nullptr);
            pressed = sliding = combo = focused = {};
        }
        view.root.reset();
        view.sources.clear();
        view.sources.emplace_back(view.name, file ? file->version : 0);
        if (!file || !file->view) return;
        view.root = clone(*file->view->root);
        expand(*view.root, view, 0);
        view.controller = file->view->controller;
        view.builtSheet = 0;

        auto& state = *lua;
        view.definition = sol::table{};
        view.updateHook = sol::protected_function{};
        const sol::optional<sol::table> definition = state["ui"]["controllers"][view.controller];
        view.self = state.create_table();
        view.self["model"] = view.model;
        view.self["name"] = view.name;
        view.self["view"] = NodeRef(*view.root);
        if (definition) {
            view.definition = *definition;
            sol::table meta = state.create_table();
            meta["__index"] = view.definition;
            view.self[sol::metatable_key] = meta;
            if (const sol::optional<sol::protected_function> hook = view.definition["update"]) view.updateHook = *hook;
        } else if (anyHandler(*view.root)) {
            logOnce(std::format("UI view '{}': nothing defines its controller; scripts/lua/ui/{}.lua needs ui.controller(\"{}\", {{ ... }})",
                                view.name, view.controller, view.controller));
        }
        assignIds(*view.root, view.self);
        if (view.definition.valid()) {
            if (const sol::optional<sol::protected_function> initialize = view.definition["initialize"]) {
                if (auto result = (*initialize)(view.self); !result.valid()) report(view.name, "initialize(self)", result);
            }
        }
    }

    void Stage::update(View& view, const float seconds) {
        if (!view.updateHook.valid()) return;
        if (auto result = view.updateHook(view.self, seconds); !result.valid()) report(view.name, "update(self, dt)", result);
    }

    void Stage::bind(View& view) {
        lua_State* state = view.model.lua_state();
        const int top = lua_gettop(state);
        view.model.push(state);
        Scope scope(state, lua_gettop(state));
        bindNode(*view.root, scope);
        lua_settop(state, top);
    }

    Stage::View* Stage::viewOf(Node& node) {
        Node* top = &node;
        while (top->parent) top = top->parent;
        for (auto& view : views) {
            if (!view->closed && view->root.get() == top) return view.get();
        }
        return nullptr;
    }

    // ---- the frame ----

    void Stage::pulse(const float seconds, const sf::Vector2f size, nk_command_buffer* canvas) {
        collect();
        // a drag whose source went away (its view closed, or was made again) is over
        if (drag && !drag->source.get()) drag.reset();
        if (!lua) return;
        time += seconds;
        hoverTime += seconds;
        if (styleEntry.version == 0) readStyle();
        for (std::size_t i = 0; i < views.size(); ++i) {
            View* view = views[i].get();
            if (view->closed) continue;
            bool made = false;
            if (outdated(*view) || redefined(*view)) {
                build(*view);
                made = true;
            }
            if (!view->root) continue;
            const auto arrange = [&] {
                bind(*view);
                if (view->builtSheet != sheetVersion) {
                    view->root->restyle();
                    view->builtSheet = sheetVersion;
                }
                applyStyles(*view->root, {&sheet});
                layoutView(*view->root, size.x, size.y, toolkit);
            };
            // a view just made is laid out once before its first update, so the controller
            // finds its nodes' sizes from the start
            if (made) arrange();
            if (view->closed || !view->root) continue;
            update(*view, seconds);
            // its update may have closed it (another scene opened)
            if (view->closed || !view->root) continue;
            arrange();
        }
        collect();
        // what the mouse is over, now everything has moved
        if (pointer) hover(pick(*pointer));
        comboHovered = -1;
        if (auto* open = combo.get(); open && pointer) {
            const auto area = comboListArea(*open, toolkit);
            if (insideRect(area, *pointer)) comboHovered = static_cast<int>((pointer->y - area.y - 2.f) / comboItemHeight(*open, toolkit));
        }
        // restyled hover and press states show this frame
        for (auto& view : views) {
            if (!view->closed && view->root) applyStyles(*view->root, {&sheet});
        }
        for (std::size_t i = 0; i < views.size(); ++i) {
            View* view = views[i].get();
            if (view->closed || !view->root) continue;
            Painter painter(canvas, toolkit, [this, view, canvas](Node& node) { drawCanvas(*view, node, canvas); }, time);
            painter.paint(*view->root);
        }
        const Painter top(canvas, toolkit, {}, time);
        if (auto* open = combo.get()) top.comboList(*open, comboHovered);
        // what is dragged, under the mouse, in front of everything
        if (dragging() && pointer) {
            const auto box = nk_rect(std::round(pointer->x - 18.f), std::round(pointer->y - 18.f), 36.f, 36.f);
            nk_push_scissor(canvas, nk_rect(0.f, 0.f, size.x, size.y));
            draw::frame(canvas, box, drag->border, drag->fill, 2.f);
            if (const auto* picture = toolkit.picture(drag->image)) draw::sprite(canvas, draw::inset(box, 4.f), *picture);
        }
        // the tooltip of what the mouse has rested on a moment
        if (pointer && !combo.get() && !dragging() && hoverTime > 0.35f) {
            for (const Node* under = hovered.get(); under; under = under->parent) {
                if (under->tooltip.empty()) continue;
                top.tooltip(under->tooltip, pointer->x, pointer->y, size.x, size.y);
                break;
            }
        }
    }

    void Stage::drawCanvas(View& view, Node& node, nk_command_buffer* canvas) {
        const auto& name = node.handlers[static_cast<std::size_t>(Event::Draw)];
        if (name.empty() || !view.self.valid() || view.closed) return;
        const sol::object function = view.self[name];
        if (function.get_type() != sol::type::function) {
            logOnce(std::format("UI view '{}': onDraw=\"#{}\" (line {}), but its controller has no function {}", view.name, name, node.line, name),
                    false);
            return;
        }
        GraphicsContext graphics{.canvas = canvas, .toolkit = &toolkit, .area = contentArea(node), .opacity = 1.f, .live = true};
        const auto handler = function.as<sol::protected_function>();
        // a canvas made by a Repeat gets its item too
        lua_State* state = lua->lua_state();
        const int top = lua_gettop(state);
        const sol::object item = pushItem(view, node) ? sol::object(state, -1) : sol::make_object(state, sol::lua_nil);
        if (auto result = handler(view.self, &graphics, graphics.area.w, graphics.area.h, item); !result.valid()) {
            report(view.name, "#" + name, result);
        }
        lua_settop(state, top);
        graphics.live = false;
    }

    // ---- input ----

    Node* Stage::pick(const sf::Vector2f position) const {
        for (auto view = views.rbegin(); view != views.rend(); ++view) {
            if ((*view)->closed || !(*view)->root) continue;
            if (auto* hit = pickNode(*(*view)->root, position)) return hit;
        }
        return nullptr;
    }

    bool Stage::captures(const sf::Vector2f position) const {
        if (dragging()) return true;
        if (const auto* open = combo.get(); open && insideRect(comboListArea(*open, toolkit), position)) return true;
        return pick(position) != nullptr;
    }

    bool Stage::consumeInteraction() { return std::exchange(interaction, false); }

    void Stage::queue(Node& node, const Event event, const std::optional<double> number, const std::optional<bool> truth,
                      std::optional<std::string> text) {
        if (!hasHandler(node, event)) return;
        pending.push_back({.target = NodeRef(node), .event = event, .number = number, .truth = truth, .text = std::move(text),
                           .at = pointer.value_or(sf::Vector2f{})});
    }

    bool Stage::dragging() const { return drag && drag->started; }

    void Stage::startDrag(const sol::protected_function_result& result) {
        if (!drag || drag->started || !result.valid() || result.return_count() < 1) return;
        const sol::object payload = result.get<sol::object>(0);
        if (payload.get_type() == sol::type::lua_nil || payload.get_type() == sol::type::none) {
            drag.reset(); // it said no
            return;
        }
        drag->started = true;
        drag->payload = payload;
        // a second value says how it looks under the mouse: { image, border, fill }
        if (result.return_count() >= 2) {
            if (const sol::object look = result.get<sol::object>(1); look.get_type() == sol::type::table) {
                const auto table = look.as<sol::table>();
                const sol::object image = table["image"];
                if (image.get_type() == sol::type::number) drag->image = image.as<int>();
                else if (image.get_type() == sol::type::string) drag->image = image.as<std::string>();
                const auto colorOf = [](const sol::object& value, const nk_color fallback) {
                    if (value.get_type() == sol::type::string) return parseColor(value.as<std::string>()).value_or(fallback);
                    return fallback;
                };
                drag->border = colorOf(table["border"], drag->border);
                drag->fill = colorOf(table["fill"], drag->fill);
            }
        }
        if (pointer) dragTo(*pointer);
    }

    void Stage::dragTo(const sf::Vector2f position) {
        if (!dragging()) return;
        Node* target = nullptr;
        for (Node* at = pick(position); at; at = at->parent) {
            if (hasHandler(*at, Event::DragOver)) {
                target = at;
                break;
            }
        }
        const auto send = [&](Node& node, const Event event) {
            if (!hasHandler(node, event)) return;
            pending.push_back({.target = NodeRef(node), .event = event, .at = position, .payload = drag->payload});
        };
        if (Node* old = drag->over.get(); old != target) {
            if (old) send(*old, Event::DragExited);
            if (target) send(*target, Event::DragEntered);
            drag->over = target ? NodeRef(*target) : NodeRef{};
        }
        if (target) send(*target, Event::DragOver);
    }

    void Stage::queueBubbling(Node& node, const Event event) {
        for (Node* at = &node; at; at = at->parent) {
            if (!hasHandler(*at, event)) continue;
            queue(*at, event);
            return;
        }
    }

    bool Stage::pushItem(View& view, const Node& node) {
        std::vector<std::pair<const Node*, int>> chain; // (Repeat, item number), innermost first
        for (const Node* at = &node; at->parent; at = at->parent) {
            if (at->parent->kind == Kind::Repeat) chain.emplace_back(at->parent, at->repeatIndex);
        }
        if (chain.empty() || !view.model.valid()) return false;
        lua_State* state = lua->lua_state();
        const int top = lua_gettop(state);
        view.model.push(state);
        Scope scope(state, lua_gettop(state));
        for (auto link = chain.rbegin(); link != chain.rend(); ++link) {
            scope.push(*link->first->repeatItems);
            bool found = lua_type(state, -1) == LUA_TTABLE;
            if (found) {
                lua_rawgeti(state, -1, link->second);
                found = lua_type(state, -1) == LUA_TTABLE;
            }
            if (!found) {
                lua_settop(state, top);
                return false;
            }
            scope.enter(lua_gettop(state));
        }
        // just the item stays, on top of where the stack was
        lua_replace(state, top + 1);
        lua_settop(state, top + 1);
        return true;
    }

    std::optional<sf::FloatRect> Stage::bounds(const ViewId id, const std::string_view name) const {
        for (const auto& view : views) {
            if (view->id != id || view->closed || !view->root) continue;
            const auto* node = view->root->find(name);
            if (!node) return std::nullopt;
            for (const Node* at = node; at; at = at->parent) {
                if (!at->shown()) return std::nullopt;
            }
            return sf::FloatRect{{node->x, node->y}, {node->width, node->height}};
        }
        return std::nullopt;
    }

    void Stage::focus(Node* node) {
        if (auto* old = focused.get(); old && old != node) {
            old->pseudo &= static_cast<std::uint8_t>(~PseudoState::Focused);
            old->styleDirty = true;
        }
        focused = node ? NodeRef(*node) : NodeRef{};
        if (node) {
            node->pseudo |= PseudoState::Focused;
            node->styleDirty = true;
        }
    }

    void Stage::textEntered(const char32_t letter) {
        auto* field = focused.get();
        if (!field || letter < 32 || letter == 127) return;
        const auto most = field->number(Prop::MaxLength, 64.f);
        // as UTF-8 (the fonts have Latin-1)
        std::string bytes;
        if (letter < 0x80) {
            bytes += static_cast<char>(letter);
        } else if (letter < 0x800) {
            bytes += static_cast<char>(0xC0 | (letter >> 6));
            bytes += static_cast<char>(0x80 | (letter & 0x3F));
        } else {
            return;
        }
        if (static_cast<float>(field->text.size() + bytes.size()) > most) return;
        field->text += bytes;
    }

    void Stage::keyPressed(const std::string_view name) {
        if (auto* field = focused.get()) {
            if (name == "Backspace" && !field->text.empty()) {
                // a whole letter, however many bytes it took
                auto end = field->text.size() - 1;
                while (end > 0 && (static_cast<unsigned char>(field->text[end]) & 0xC0) == 0x80) --end;
                field->text.erase(end);
            } else if (name == "Enter") {
                queue(*field, Event::Action, std::nullopt, std::nullopt, field->text);
                focus(nullptr);
            } else if (name == "Escape") {
                focus(nullptr);
            }
            return;
        }
        keys.emplace_back(name);
    }

    void Stage::hover(Node* node) {
        if (node && node->disabled()) node = nullptr;
        if (hovered.get() == node && (node || hoverChain.empty())) return;
        hovered = node ? NodeRef(*node) : NodeRef{};
        hoverTime = 0.f;
        std::vector<NodeRef> chain;
        for (Node* at = node; at; at = at->parent) chain.emplace_back(*at);
        const auto holds = [](const std::vector<NodeRef>& list, const Node* wanted) {
            return std::ranges::any_of(list, [&](const NodeRef& ref) { return ref.get() == wanted; });
        };
        // left: the innermost first; entered: the outermost first (as JavaFX tells them)
        for (const auto& ref : hoverChain) {
            Node* left = ref.get();
            if (!left || holds(chain, left)) continue;
            left->pseudo &= static_cast<std::uint8_t>(~PseudoState::Hover);
            left->styleDirty = true;
            queue(*left, Event::MouseExited);
        }
        for (auto ref = chain.rbegin(); ref != chain.rend(); ++ref) {
            Node* entered = ref->get();
            if (holds(hoverChain, entered)) continue;
            entered->pseudo |= PseudoState::Hover;
            entered->styleDirty = true;
            queue(*entered, Event::MouseEntered);
        }
        hoverChain = std::move(chain);
    }

    void Stage::pointerMoved(const sf::Vector2f position) {
        pointer = position;
        if (auto* slider = sliding.get()) {
            const auto value = sliderValueAt(*slider, position.x);
            if (value != slider->value) {
                slider->value = value;
                queue(*slider, Event::Action, value);
            }
        }
        Node* under = pick(position);
        hover(under);
        if (under && !under->disabled()) queueBubbling(*under, Event::MouseMoved);
        if (drag && !drag->asked && (position - drag->pressedAt).length() >= 5.f) {
            // far enough to be a drag: its source is asked what is dragged
            drag->asked = true;
            if (auto* source = drag->source.get()) {
                pending.push_back({.target = NodeRef(*source), .event = Event::DragDetected, .at = drag->pressedAt});
            }
        }
        dragTo(position);
    }

    void Stage::pointerPressed(const sf::Vector2f position) {
        pointer = position;
        if (auto* open = combo.get()) {
            // a press anywhere closes the list; on an option it picks it
            const auto area = comboListArea(*open, toolkit);
            if (insideRect(area, position)) {
                const auto index = static_cast<std::size_t>((position.y - area.y - 2.f) / comboItemHeight(*open, toolkit));
                if (index < open->items.size()) {
                    open->value = static_cast<double>(index + 1);
                    queue(*open, Event::Action, open->value);
                }
            }
            open->pseudo &= static_cast<std::uint8_t>(~PseudoState::Showing);
            open->styleDirty = true;
            combo = {};
            interaction = true;
            return;
        }
        Node* node = pick(position);
        // a press anywhere but on it ends typing into a text field
        focus(node && node->kind == Kind::TextField && !node->disabled() ? node : nullptr);
        if (!node) return;
        interaction = true;
        if (node->disabled()) return;
        pressed = NodeRef(*node);
        node->pseudo |= PseudoState::Pressed;
        node->styleDirty = true;
        queueBubbling(*node, Event::MousePressed);
        // a drag may start from it (or from a parent that drags)
        drag.reset();
        for (Node* at = node; at; at = at->parent) {
            if (!hasHandler(*at, Event::DragDetected)) continue;
            drag = std::make_unique<Drag>();
            drag->source = NodeRef(*at);
            drag->pressedAt = position;
            break;
        }
        if (node->kind == Kind::Slider) {
            sliding = NodeRef(*node);
            const auto value = sliderValueAt(*node, position.x);
            if (value != node->value) {
                node->value = value;
                queue(*node, Event::Action, value);
            }
        } else if (node->kind == Kind::ComboBox && !node->items.empty()) {
            combo = NodeRef(*node);
            node->pseudo |= PseudoState::Showing;
        }
    }

    void Stage::pointerReleased(const sf::Vector2f position) {
        pointer = position;
        sliding = {};
        Node* node = pressed.get();
        pressed = {};
        if (dragging()) {
            // let go: dropped on the target it is over (if any), then the source hears how it went
            dragTo(position);
            dropAccepted = false;
            const auto payload = drag->payload;
            if (Node* target = drag->over.get()) {
                if (hasHandler(*target, Event::DragDropped)) {
                    pending.push_back({.target = NodeRef(*target), .event = Event::DragDropped, .at = position, .payload = payload});
                }
                if (hasHandler(*target, Event::DragExited)) {
                    pending.push_back({.target = NodeRef(*target), .event = Event::DragExited, .at = position, .payload = payload});
                }
            }
            if (Node* source = drag->source.get(); source && hasHandler(*source, Event::DragDone)) {
                pending.push_back({.target = NodeRef(*source), .event = Event::DragDone, .at = position, .payload = payload});
            }
            drag.reset();
            interaction = true;
            if (node) {
                node->pseudo &= static_cast<std::uint8_t>(~PseudoState::Pressed);
                node->styleDirty = true;
            }
            return; // a drag isn't a click
        }
        drag.reset();
        if (!node) return;
        node->pseudo &= static_cast<std::uint8_t>(~PseudoState::Pressed);
        node->styleDirty = true;
        queueBubbling(*node, Event::MouseReleased);
        if (!inside(*node, position) || node->disabled()) return;
        switch (node->kind) {
            case Kind::Button: queue(*node, Event::Action); break;
            case Kind::ToggleButton:
            case Kind::CheckBox:
                node->selected = !node->selected;
                node->styleDirty = true;
                queue(*node, Event::Action, std::nullopt, node->selected);
                break;
            default: break;
        }
        queueBubbling(*node, Event::MouseClicked);
    }

    void Stage::pointerLeft() {
        pointer.reset();
        hover(nullptr);
    }

    void Stage::wheel(const sf::Vector2f position, const float delta) {
        pointer = position;
        Node* node = pick(position);
        bool told = false;
        for (Node* at = node; at; at = at->parent) {
            if (!told && hasHandler(*at, Event::Scroll)) {
                queue(*at, Event::Scroll, delta);
                told = true;
            }
            if (at->kind == Kind::ScrollPane) {
                at->scroll -= delta * ScrollStep;
                break;
            }
        }
    }

    void Stage::dispatch() {
        collect();
        if (!lua) return;
        auto events = std::exchange(pending, {});
        for (auto& event : events) {
            Node* node = event.target.get();
            if (!node) continue;
            View* view = viewOf(*node);
            if (!view || !view->self.valid()) continue;
            const auto& name = node->handlers[static_cast<std::size_t>(event.event)];
            const sol::object function = view->self[name];
            if (function.get_type() != sol::type::function) {
                logOnce(std::format("UI view '{}': {}=\"#{}\" (line {}), but its controller has no function {}", view->name,
                                    eventXmlName(event.event), name, node->line, name),
                        false);
                continue;
            }
            auto details = lua->create_table();
            details["node"] = NodeRef(*node);
            details["x"] = event.at.x;
            details["y"] = event.at.y;
            if (event.number) details["value"] = *event.number;
            if (event.truth) details["value"] = *event.truth;
            if (event.text) details["value"] = *event.text;
            if (event.payload.valid()) details["payload"] = event.payload;
            // a drag's source hears whether the drop took it
            if (event.event == Event::DragDone) details["value"] = dropAccepted;
            // the item of the Repeat it was made for, if it was
            {
                lua_State* state = lua->lua_state();
                const int top = lua_gettop(state);
                if (pushItem(*view, *node)) details["item"] = sol::object(state, -1);
                lua_settop(state, top);
            }
            const auto handler = function.as<sol::protected_function>();
            auto result = handler(view->self, details);
            if (!result.valid()) {
                report(view->name, "#" + name, result);
                if (event.event == Event::DragDetected) drag.reset();
                continue;
            }
            if (event.event == Event::DragDetected) startDrag(result);
            if (event.event == Event::DragDropped) dropAccepted = result.return_count() >= 1 && result.get<sol::object>(0).is<bool>() &&
                                                                  result.get<bool>(0);
        }
        // keys go to the controllers' key(self, name), the view on top first, until one says it took it
        for (const auto& key : std::exchange(keys, {})) {
            for (auto at = views.size(); at-- > 0;) {
                if (at >= views.size()) continue;
                View* view = views[at].get();
                if (view->closed || !view->self.valid()) continue;
                const sol::object function = view->self["key"];
                if (function.get_type() != sol::type::function) continue;
                auto result = function.as<sol::protected_function>()(view->self, key);
                if (!result.valid()) {
                    report(view->name, "key(self, name)", result);
                    continue;
                }
                if (result.get_type() == sol::type::boolean && result.get<bool>()) break;
            }
        }
        collect();
    }
}
