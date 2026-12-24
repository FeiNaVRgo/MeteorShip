// lua_ui_bind: see lua_ui_bindings.h
#include "ui/Lua/lua_ui_bindings.h"
#include "engine/Scripting/sol_optional_compat.h"

#include <algorithm>
#include <cstdint>
#include <format>
#include <stdexcept>
#include <variant>
#include <string>
#include <vector>

#include <sol/sol.hpp>

#include "ui/Draw.h"
#include "ui/Graph/Graphics.h"
#include "ui/Graph/Node.h"
#include "ui/Graph/Theme.h"

namespace ms::ui::lua {
    namespace {
        using namespace graph;


        double packed(const nk_color color) {
            return static_cast<double>((static_cast<std::uint32_t>(color.r) << 24u) | (static_cast<std::uint32_t>(color.g) << 16u) |
                                       (static_cast<std::uint32_t>(color.b) << 8u) | static_cast<std::uint32_t>(color.a));
        }

        FontId fontArg(const sol::object& value) {
            if (value.get_type() != sol::type::string) return FontId::Body;
            if (const auto font = parseValue(ValueType::Font, value.as<std::string>())) return static_cast<FontId>(std::get<int>(*font));
            throw std::runtime_error(std::format("\"{}\" is not a font", value.as<std::string>()));
        }

        std::variant<int, std::string> imageArg(const sol::object& value) {
            if (value.get_type() == sol::type::number) return value.as<int>();
            if (value.get_type() == sol::type::string) return value.as<std::string>();
            return 0;
        }

        const GraphicsContext& drawing(const GraphicsContext* graphics) {
            if (!graphics || !graphics->live) throw std::runtime_error("a canvas can only be drawn on while its onDraw runs");
            return *graphics;
        }

        Node& live(const NodeRef& ref) {
            auto* node = ref.get();
            if (!node) throw std::runtime_error("this UI node is gone: its view closed, or was made again from its file");
            return *node;
        }

        sol::object toLua(const Value& value, sol::this_state state) {
            sol::state_view lua(state);
            if (const auto* number = std::get_if<float>(&value)) return sol::make_object(lua, *number);
            if (const auto* truth = std::get_if<bool>(&value)) return sol::make_object(lua, *truth);
            if (const auto* integer = std::get_if<int>(&value)) return sol::make_object(lua, *integer);
            if (const auto* color = std::get_if<nk_color>(&value)) return sol::make_object(lua, colorText(*color));
            if (const auto* insets = std::get_if<Insets>(&value)) {
                return lua.create_table_with("top", insets->top, "right", insets->right, "bottom", insets->bottom, "left", insets->left);
            }
            if (const auto* pos = std::get_if<Pos>(&value)) return lua.create_table_with("x", pos->x, "y", pos->y);
            return sol::make_object(lua, sol::lua_nil);
        }

        Value fromLua(const sol::object& object, const PropInfo& property) {
            switch (object.get_type()) {
                case sol::type::lua_nil: return {};
                case sol::type::boolean: return property.type == ValueType::Boolean ? Value{object.as<bool>()} : Value{};
                case sol::type::number: {
                    const auto number = object.as<float>();
                    if (property.type == ValueType::Number) return Value{number};
                    if (property.type == ValueType::Insets) return Value{Insets{number, number, number, number}};
                    if (property.type == ValueType::Boolean) return Value{number != 0.f};
                    break;
                }
                case sol::type::string: {
                    const auto text = object.as<std::string>();
                    if (auto parsed = parseValue(property.type, text)) return *parsed;
                    throw std::runtime_error(std::format("{} can't be \"{}\"", property.lua, text));
                }
                case sol::type::table:
                    if (property.type == ValueType::Insets) {
                        const auto table = object.as<sol::table>();
                        return Value{Insets{table.get_or("top", 0.f), table.get_or("right", 0.f), table.get_or("bottom", 0.f),
                                            table.get_or("left", 0.f)}};
                    }
                    break;
                default: break;
            }
            throw std::runtime_error(std::format("{} can't be a {}", property.lua, sol::type_name(object.lua_state(), object.get_type())));
        }

        sol::object get(const NodeRef& ref, const std::string& key, const sol::table& methods, sol::this_state state) {
            if (const sol::object method = methods[key]; method.valid()) return method;
            const auto& node = live(ref);
            sol::state_view lua(state);
            if (key == "id") return sol::make_object(lua, node.id);
            if (key == "kind") return sol::make_object(lua, std::string(kindName(node.kind)));
            if (key == "text") return sol::make_object(lua, node.text);
            if (key == "value") return sol::make_object(lua, node.value);
            if (key == "selected") return sol::make_object(lua, node.selected);
            if (key == "items") return sol::make_object(lua, sol::as_table(node.items));
            if (key == "image") {
                if (const auto* number = std::get_if<int>(&node.image)) return sol::make_object(lua, *number);
                return sol::make_object(lua, std::get<std::string>(node.image));
            }
            if (key == "tooltip") return sol::make_object(lua, node.tooltip);
            if (key == "x") return sol::make_object(lua, node.x);
            if (key == "y") return sol::make_object(lua, node.y);
            if (key == "width") return sol::make_object(lua, node.width);
            if (key == "height") return sol::make_object(lua, node.height);
            if (const auto* property = propByLua(key)) return toLua(node.valueOf(property->prop), state);
            throw std::runtime_error(std::format("a {} has no '{}'", kindName(node.kind), key));
        }

        void set(const NodeRef& ref, const std::string& key, const sol::object& value) {
            auto& node = live(ref);
            if (key == "text") {
                node.text = value.get_type() == sol::type::number ? std::format("{}", value.as<double>()) : value.as<std::string>();
                return;
            }
            if (key == "value") {
                node.value = value.as<double>();
                return;
            }
            if (key == "selected") {
                node.selected = value.as<bool>();
                node.styleDirty = true;
                return;
            }
            if (key == "items") {
                node.items.clear();
                for (const auto& [index, item] : value.as<sol::table>()) node.items.push_back(item.as<std::string>());
                return;
            }
            if (key == "tooltip") {
                node.tooltip = value.get_type() == sol::type::string ? value.as<std::string>() : std::string{};
                return;
            }
            if (key == "image") {
                if (value.get_type() == sol::type::number) node.image = value.as<int>();
                else if (value.get_type() == sol::type::string) node.image = value.as<std::string>();
                else node.image = 0;
                return;
            }
            if (const auto* property = propByLua(key)) {
                const bool wasDisabled = node.flag(Prop::Disable);
                node.setValue(property->prop, fromLua(value, *property));
                // :disabled reaches everything in it
                if (node.flag(Prop::Disable) != wasDisabled) node.restyle();
                return;
            }
            throw std::runtime_error(std::format("a {} has no '{}' to set", kindName(node.kind), key));
        }
    }

    nk_color colorArg(const sol::object& value, const nk_color fallback) {
        if (value.get_type() == sol::type::number) {
            const auto packed = static_cast<std::uint32_t>(value.as<double>());
            return nk_color{static_cast<nk_byte>(packed >> 24u), static_cast<nk_byte>(packed >> 16u), static_cast<nk_byte>(packed >> 8u),
                            static_cast<nk_byte>(packed)};
        }
        if (value.get_type() == sol::type::string) {
            if (const auto color = parseColor(value.as<std::string>())) return *color;
            throw std::runtime_error(std::format("\"{}\" is not a colour", value.as<std::string>()));
        }
        return fallback;
    }

    void lua_ui_bind(sol::state& lua) {
        // a Canvas's onDraw(self, g, width, height): g draws in the canvas's own pixels
        lua.new_usertype<GraphicsContext>("UiGraphics", sol::no_constructor,
            "rect", [](const GraphicsContext* g, const float x, const float y, const float w, const float h, const sol::object& color) {
                drawing(g).rect(x, y, w, h, colorArg(color, theme().text));
            },
            "frame", [](const GraphicsContext* g, const float x, const float y, const float w, const float h, const sol::object& border,
                        const sol::object& fill, const sol::optional<float> step, const sol::optional<float> thickness) {
                drawing(g).frame(x, y, w, h, colorArg(border, theme().border), colorArg(fill, ui::draw::Clear), step.value_or(0.f),
                                 thickness.value_or(2.f));
            },
            "dashed", [](const GraphicsContext* g, const float x, const float y, const float w, const float h, const sol::object& color,
                         const sol::optional<float> thickness) {
                drawing(g).dashed(x, y, w, h, colorArg(color, theme().empty), thickness.value_or(2.f));
            },
            "outline", [](const GraphicsContext* g, const float x, const float y, const float w, const float h, const sol::object& color,
                          const sol::optional<float> thickness) {
                drawing(g).outline(x, y, w, h, colorArg(color, theme().text), thickness.value_or(2.f));
            },
            "line", [](const GraphicsContext* g, const float x0, const float y0, const float x1, const float y1, const float thickness,
                       const sol::object& color) { drawing(g).line(x0, y0, x1, y1, thickness, colorArg(color, theme().text)); },
            // round shapes and triangles, in rows of `pixel` px (2 unless given)
            "disc", [](const GraphicsContext* g, const float x, const float y, const float radius, const sol::object& color,
                       const sol::optional<float> pixel) {
                drawing(g).disc(x, y, radius, colorArg(color, theme().text), std::max(1.f, pixel.value_or(2.f)));
            },
            "ring", [](const GraphicsContext* g, const float x, const float y, const float radius, const sol::object& color,
                       const sol::optional<float> thickness, const sol::optional<float> pixel) {
                drawing(g).ring(x, y, radius, colorArg(color, theme().text), thickness.value_or(2.f), std::max(1.f, pixel.value_or(2.f)));
            },
            "triangle", [](const GraphicsContext* g, const float x0, const float y0, const float x1, const float y1, const float x2,
                           const float y2, const sol::object& color) {
                drawing(g).triangle(x0, y0, x1, y1, x2, y2, colorArg(color, theme().text));
            },
            "text", [](const GraphicsContext* g, const float x, const float baseline, const std::string& words, const sol::object& font,
                       const sol::object& color, const sol::optional<bool> halo) {
                drawing(g).text(x, baseline, words, fontArg(font), colorArg(color, theme().text), halo.value_or(false));
            },
            "text_width", [](const GraphicsContext* g, const std::string& words, const sol::object& font) {
                return drawing(g).textWidth(words, fontArg(font));
            },
            "cap", [](const GraphicsContext* g, const sol::object& font) { return drawing(g).cap(fontArg(font)); },
            "sprite", [](const GraphicsContext* g, const sol::object& image, const float x, const float y, const float w, const float h,
                         const sol::object& tint, const sol::optional<float> most, const sol::optional<bool> bottom) {
                drawing(g).sprite(imageArg(image), x, y, w, h, colorArg(tint, ui::draw::White), most.value_or(0.f), bottom.value_or(false));
            },
            "push_clip", [](GraphicsContext* g, const float x, const float y, const float w, const float h) {
                const auto& live = drawing(g);
                const auto outer = live.canvas->clip;
                const float x0 = std::max(outer.x, live.area.x + x), y0 = std::max(outer.y, live.area.y + y);
                const float x1 = std::min(outer.x + outer.w, live.area.x + x + w), y1 = std::min(outer.y + outer.h, live.area.y + y + h);
                nk_push_scissor(live.canvas, nk_rect(x0, y0, std::max(0.f, x1 - x0), std::max(0.f, y1 - y0)));
                return std::vector<float>{outer.x, outer.y, outer.w, outer.h};
            },
            "pop_clip", [](const GraphicsContext* g, const std::vector<float>& clip) {
                if (clip.size() == 4) nk_push_scissor(drawing(g).canvas, nk_rect(clip[0], clip[1], clip[2], clip[3]));
            });
        sol::table helpers = lua["ui"].get_or_create<sol::table>();
        // colours as numbers for a canvas, and ways to change them
        helpers["color"] = [](const std::string& name) {
            const auto color = parseColor(name);
            if (!color) throw std::runtime_error(std::format("\"{}\" is not a colour", name));
            return packed(*color);
        };
        helpers["rgba"] = [](const int r, const int g, const int b, const sol::optional<int> a) {
            return packed(nk_color{static_cast<nk_byte>(r), static_cast<nk_byte>(g), static_cast<nk_byte>(b), static_cast<nk_byte>(a.value_or(255))});
        };
        helpers["scale"] = [](const sol::object& color, const float by) { return packed(ui::draw::scaled(colorArg(color, ui::draw::Clear), by)); };
        helpers["fade"] = [](const sol::object& color, const float by) { return packed(ui::draw::faded(colorArg(color, ui::draw::Clear), by)); };
        // a well-mixed hash of n (the same every frame: noise for a canvas's animations)
        helpers["hash"] = [](const std::int64_t n) { return static_cast<std::int64_t>(ui::draw::hash32(static_cast<std::uint32_t>(n))); };

        sol::table methods = lua.create_table();
        methods["add_class"] = [](const NodeRef& ref, const std::string& name) { live(ref).addClass(name); };
        methods["remove_class"] = [](const NodeRef& ref, const std::string& name) { live(ref).removeClass(name); };
        methods["has_class"] = [](const NodeRef& ref, const std::string& name) { return live(ref).hasClass(name); };
        methods["toggle_class"] = [](const NodeRef& ref, const std::string& name, const bool on) {
            if (on) live(ref).addClass(name);
            else live(ref).removeClass(name);
        };
        methods["lookup"] = [](const NodeRef& ref, const std::string& id) -> sol::optional<NodeRef> {
            if (auto* found = live(ref).find(id)) return NodeRef(*found);
            return sol::nullopt;
        };
        methods["valid"] = [](const NodeRef& ref) { return ref.get() != nullptr; };

        lua.new_usertype<NodeRef>("UiNode", sol::no_constructor,
            sol::meta_function::index, [methods](const NodeRef& ref, const std::string& key, sol::this_state state) {
                return get(ref, key, methods, state);
            },
            sol::meta_function::new_index, [](const NodeRef& ref, const std::string& key, const sol::object& value) { set(ref, key, value); },
            sol::meta_function::equal_to, [](const NodeRef& a, const NodeRef& b) { return a == b; },
            sol::meta_function::to_string, [](const NodeRef& ref) {
                const auto* node = ref.get();
                return node ? std::format("UiNode({} {})", kindName(node->kind), node->id) : std::string("UiNode(gone)");
            });
    }
}
