#include "game/UI/Layout.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <format>
#include <set>
#include <utility>

#include <tinyxml2.h>

#include "game/UI/UiDraw.h"

// Reads assets/screens/<name>.xml into a layout::Screen (UI_SCREENS.md says what each element
// and attribute means). Everything is checked here, once, so drawing never meets a bad value.

namespace ms::ui::layout {
    namespace {
        using Error = std::unexpected<std::string>;

        constexpr std::array<std::pair<std::string_view, nk_color>, 25> Colors{{
            {"background", draw::Background},
            {"panel-fill", draw::PanelFill},
            {"panel-dither", draw::PanelDither},
            {"panel-border", draw::PanelBorder},
            {"slot-fill", draw::SlotFill},
            {"slot-border", draw::SlotBorder},
            {"slot-empty", draw::SlotEmpty},
            {"rule", draw::Rule},
            {"cyan", draw::Cyan},
            {"cyan-mid", draw::CyanMid},
            {"cyan-deep", draw::CyanDeep},
            {"halo", draw::Halo},
            {"ink", draw::Ink},
            {"text", draw::Text},
            {"text-dim", draw::TextDim},
            {"label", draw::Label},
            {"bar-off", draw::BarOff},
            {"hull-off", draw::HullOff},
            {"better", draw::Better},
            {"worse", draw::Worse},
            {"warn", draw::Warn},
            {"dim", draw::Dim},
            {"backing", draw::Backing},
            {"clear", draw::Clear},
            {"white", draw::White},
        }};

        constexpr std::array<std::pair<std::string_view, Font>, 8> Fonts{{
            {"body", Font::Body},
            {"small", Font::Small},
            {"label", Font::Label},
            {"label-bold", Font::LabelBold},
            {"number", Font::Number},
            {"number-large", Font::NumberLarge},
            {"title", Font::Title},
            {"mono", Font::Mono},
        }};

        constexpr std::array<std::pair<std::string_view, ButtonStyle>, 5> ButtonStyles{{
            {"primary", ButtonStyle::Primary},
            {"secondary", ButtonStyle::Secondary},
            {"danger", ButtonStyle::Danger},
            {"tab", ButtonStyle::Tab},
            {"tab-active", ButtonStyle::TabActive},
        }};

        constexpr std::array<std::pair<std::string_view, Look>, 3> Looks{{
            {"glass", Look::Glass},
            {"solid", Look::Solid},
            {"none", Look::None},
        }};

        constexpr std::array<std::pair<std::string_view, Align>, 3> Aligns{{
            {"left", Align::Left},
            {"center", Align::Center},
            {"right", Align::Right},
        }};

        constexpr std::array<std::pair<std::string_view, Anchor>, 9> Anchors{{
            {"top-left", {0.f, 0.f}},
            {"top", {0.5f, 0.f}},
            {"top-right", {1.f, 0.f}},
            {"left", {0.f, 0.5f}},
            {"center", {0.5f, 0.5f}},
            {"right", {1.f, 0.5f}},
            {"bottom-left", {0.f, 1.f}},
            {"bottom", {0.5f, 1.f}},
            {"bottom-right", {1.f, 1.f}},
        }};

        // ---- what each element is and what it may hold ----

        struct ElementInfo {
            std::string_view name;
            Kind kind;
            std::vector<std::string_view> attributes; // besides "if"
            bool hasText = false;                     // its words are its content
        };

        const std::vector<ElementInfo>& elements() {
            static const std::vector<ElementInfo> list{
                {"layer", Kind::Layer, {"background"}},
                {"panel", Kind::Panel, {"anchor", "pivot", "x", "y", "w", "h", "look"}},
                {"row", Kind::Row, {"h", "cols"}},
                {"list", Kind::List, {"bind"}},
                {"rule", Kind::Rule, {}},
                {"spacer", Kind::Spacer, {"h"}},
                {"text", Kind::Text, {"anchor", "x", "y", "h", "font", "color", "halo", "align"}, true},
                {"title", Kind::Text, {"anchor", "x", "y", "h", "font", "color", "halo", "align"}, true},
                {"button", Kind::Button, {"h", "action", "arg", "style", "enabled"}, true},
                {"slider", Kind::Slider, {"h", "action", "arg", "value", "min", "max", "step"}},
                {"checkbox", Kind::Checkbox, {"h", "action", "arg", "value"}},
                {"combo", Kind::Combo, {"h", "action", "arg", "value", "options", "popup-w", "popup-h", "item-h"}},
                {"skip", Kind::Skip, {"count"}},
            };
            return list;
        }

        // the elements each parent may hold; a layer's texts are placed, not in rows
        constexpr std::array<std::string_view, 2> ScreenChildren{"layer", "panel"};
        constexpr std::array<std::string_view, 2> LayerChildren{"text", "title"};
        constexpr std::array<std::string_view, 10> PanelChildren{"row", "list", "rule", "spacer", "text", "title",
                                                                  "button", "slider", "checkbox", "combo"};
        constexpr std::array<std::string_view, 7> RowChildren{"text", "title", "button", "slider", "checkbox", "combo", "skip"};

        template<typename T, std::size_t N>
        std::string names(const std::array<std::pair<std::string_view, T>, N>& table) {
            std::string list;
            for (const auto& [name, value] : table) {
                if (!list.empty()) list += ", ";
                list += name;
            }
            return list;
        }

        template<std::size_t N>
        std::string names(const std::array<std::string_view, N>& table) {
            std::string list;
            for (const auto name : table) {
                if (!list.empty()) list += ", ";
                list += "<" + std::string(name) + ">";
            }
            return list;
        }

        std::string_view trim(std::string_view text) {
            const auto first = text.find_first_not_of(" \t\r\n");
            if (first == std::string_view::npos) return {};
            const auto last = text.find_last_not_of(" \t\r\n");
            return text.substr(first, last - first + 1);
        }

        bool isKey(const std::string_view key) {
            if (key.empty()) return false;
            return std::ranges::all_of(key, [](const char c) {
                return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
            });
        }

        std::optional<Path> readPath(std::string_view text) {
            text = trim(text);
            if (text.size() >= 2 && text.front() == '{' && text.back() == '}') text = trim(text.substr(1, text.size() - 2));
            Path path;
            if (!text.empty() && text.front() == '!') {
                path.negated = true;
                text = trim(text.substr(1));
            }
            while (true) {
                const auto dot = text.find('.');
                const auto key = text.substr(0, dot);
                if (!isKey(key)) return std::nullopt;
                path.keys.emplace_back(key);
                if (dot == std::string_view::npos) break;
                text = text.substr(dot + 1);
            }
            return path;
        }

        std::optional<float> readFloat(std::string_view text) {
            text = trim(text);
            float value = 0.f;
            const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
            if (error != std::errc{} || end != text.data() + text.size()) return std::nullopt;
            return value;
        }

        std::optional<nk_color> readColor(std::string_view text) {
            text = trim(text);
            for (const auto& [name, color] : Colors) {
                if (name == text) return color;
            }
            if (text.size() != 7 && text.size() != 9) return std::nullopt;
            if (text.front() != '#') return std::nullopt;
            std::uint32_t value = 0;
            const auto digits = text.substr(1);
            const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), value, 16);
            if (error != std::errc{} || end != digits.data() + digits.size()) return std::nullopt;
            if (digits.size() == 6) value = (value << 8u) | 0xFFu;
            return nk_color{static_cast<nk_byte>(value >> 24u), static_cast<nk_byte>(value >> 16u),
                            static_cast<nk_byte>(value >> 8u), static_cast<nk_byte>(value)};
        }

        template<typename T, std::size_t N>
        std::optional<T> lookUp(const std::array<std::pair<std::string_view, T>, N>& table, std::string_view text) {
            text = trim(text);
            for (const auto& [name, value] : table) {
                if (name == text) return value;
            }
            return std::nullopt;
        }

        std::expected<Template, std::string> readTemplate(const std::string_view text) {
            Template result;
            std::string literal;
            std::size_t at = 0;
            while (at < text.size()) {
                const char c = text[at];
                // "{{" and "}}" are the braces themselves
                if ((c == '{' || c == '}') && at + 1 < text.size() && text[at + 1] == c) {
                    literal += c;
                    at += 2;
                    continue;
                }
                if (c == '}') return std::unexpected(std::format("'}}' without '{{' in \"{}\"", text));
                if (c != '{') {
                    literal += c;
                    ++at;
                    continue;
                }
                const auto close = text.find('}', at);
                if (close == std::string_view::npos) return std::unexpected(std::format("'{{' without '}}' in \"{}\"", text));
                auto path = readPath(text.substr(at + 1, close - at - 1));
                if (!path) {
                    return std::unexpected(std::format("\"{}\" is not a binding (names of letters, digits and _, joined by dots)",
                                                       text.substr(at, close - at + 1)));
                }
                result.parts.push_back({std::move(literal), std::move(path)});
                literal.clear();
                at = close + 1;
            }
            if (!literal.empty() || result.parts.empty()) result.parts.push_back({std::move(literal), std::nullopt});
            return result;
        }

        // ---- reading one element ----

        class Reader {
            std::vector<std::string>& warnings;

        public:
            explicit Reader(std::vector<std::string>& warnings) : warnings(warnings) {}

            std::expected<Node, std::string> element(const tinyxml2::XMLElement& xml, const ElementInfo& info) {
                Node node;
                node.kind = info.kind;
                node.element = info.name;
                node.line = xml.GetLineNum();
                const auto where = [&](const std::string_view attribute) {
                    return std::format("line {}: <{}> {}", node.line, info.name, attribute);
                };

                if (info.name == "title") {
                    node.font = Font::NumberLarge;
                    node.color = draw::Cyan;
                    node.halo = true;
                }

                for (const auto* attribute = xml.FirstAttribute(); attribute; attribute = attribute->Next()) {
                    const std::string_view name = attribute->Name();
                    const std::string_view value = attribute->Value();
                    if (name != "if" && std::ranges::find(info.attributes, name) == info.attributes.end()) {
                        std::string known = "if";
                        for (const auto other : info.attributes) known += ", " + std::string(other);
                        warnings.push_back(std::format("line {}: <{}> has no attribute '{}' ({}); ignored", node.line,
                                                       info.name, name, known));
                        continue;
                    }
                    if (auto problem = attributeOf(node, name, value); !problem.empty()) {
                        return Error(where(std::format("{}=\"{}\": {}", name, value, problem)));
                    }
                }
                if (!xml.Attribute("pivot")) node.pivot = node.anchor;

                if (info.hasText) {
                    const char* content = xml.GetText();
                    auto words = readTemplate(content ? trim(content) : std::string_view{});
                    if (!words) return Error(where(words.error()));
                    node.text = std::move(*words);
                } else if (info.kind != Kind::Layer && info.kind != Kind::Panel && info.kind != Kind::Row &&
                           info.kind != Kind::List && xml.GetText() && !trim(xml.GetText()).empty()) {
                    warnings.push_back(std::format("line {}: <{}> shows no text; \"{}\" ignored", node.line, info.name,
                                                   trim(xml.GetText())));
                }

                // what a control can't do without
                const bool control = info.kind == Kind::Button || info.kind == Kind::Slider ||
                                     info.kind == Kind::Checkbox || info.kind == Kind::Combo;
                if (control && node.action.empty()) return Error(where("needs an action=\"name\" for its script"));
                if ((info.kind == Kind::Slider || info.kind == Kind::Checkbox || info.kind == Kind::Combo) && !node.value) {
                    return Error(where("needs a value=\"{binding}\" to show"));
                }
                if (info.kind == Kind::Combo && !node.options) return Error(where("needs options=\"{binding}\", a list of texts"));
                if (info.kind == Kind::Panel && node.width <= 0.f) return Error(where("needs a width, w=\"...\""));
                if (info.kind == Kind::List && !node.bind) return Error(where("needs bind=\"{binding}\", the list to repeat for"));
                return node;
            }

        private:
            // "" when it was understood, else what is wrong with it
            std::string attributeOf(Node& node, const std::string_view name, const std::string_view value) {
                const auto number = [&](float& into, const bool positive) -> std::string {
                    const auto read = readFloat(value);
                    if (!read) return "not a number";
                    if (positive && *read <= 0.f) return "must be more than 0";
                    into = *read;
                    return {};
                };
                const auto path = [&](std::optional<Path>& into) -> std::string {
                    into = readPath(value);
                    return into ? std::string{} : "not a binding (a name, or names joined by dots)";
                };
                const auto numberOrPath = [&](Number& into) -> std::string {
                    if (const auto read = readFloat(value)) {
                        into = Number{*read, std::nullopt};
                        return {};
                    }
                    const auto bound = readPath(value);
                    if (!bound || bound->negated) return "neither a number nor a {binding}";
                    into = Number{into.value, bound};
                    return {};
                };

                if (name == "if") return path(node.condition);
                if (name == "anchor") {
                    const auto anchor = lookUp(Anchors, value);
                    if (!anchor) return "not a point (" + names(Anchors) + ")";
                    node.anchor = *anchor;
                    return {};
                }
                if (name == "pivot") {
                    const auto pivot = lookUp(Anchors, value);
                    if (!pivot) return "not a point (" + names(Anchors) + ")";
                    node.pivot = *pivot;
                    return {};
                }
                if (name == "x") return number(node.x, false);
                if (name == "y") return number(node.y, false);
                if (name == "w") return number(node.width, true);
                if (name == "h") {
                    if (trim(value) == "auto" && node.kind == Kind::Panel) {
                        node.height.reset();
                        return {};
                    }
                    float height = 0.f;
                    if (auto problem = number(height, true); !problem.empty()) {
                        return node.kind == Kind::Panel ? problem + " (or auto)" : problem;
                    }
                    node.height = height;
                    return {};
                }
                if (name == "look") {
                    const auto look = lookUp(Looks, value);
                    if (!look) return "not a look (" + names(Looks) + ")";
                    node.look = *look;
                    return {};
                }
                if (name == "background" || name == "halo") {
                    const auto text = trim(value);
                    if (text != "true" && text != "false") return "must be true or false";
                    (name == "background" ? node.background : node.halo) = text == "true";
                    return {};
                }
                if (name == "font") {
                    const auto font = lookUp(Fonts, value);
                    if (!font) return "not a font (" + names(Fonts) + ")";
                    node.font = *font;
                    return {};
                }
                if (name == "color") {
                    const auto color = readColor(value);
                    if (!color) return "not a colour (" + names(Colors) + ", or #rrggbb / #rrggbbaa)";
                    node.color = *color;
                    return {};
                }
                if (name == "align") {
                    const auto align = lookUp(Aligns, value);
                    if (!align) return "not an alignment (" + names(Aligns) + ")";
                    node.align = *align;
                    return {};
                }
                if (name == "style") {
                    const auto style = lookUp(ButtonStyles, value);
                    if (!style) return "not a button style (" + names(ButtonStyles) + ")";
                    node.style = *style;
                    return {};
                }
                if (name == "action") {
                    if (!isKey(trim(value))) return "not an action name (letters, digits and _)";
                    node.action = trim(value);
                    return {};
                }
                if (name == "arg") {
                    auto arg = readTemplate(value);
                    if (!arg) return arg.error();
                    node.arg = std::move(*arg);
                    return {};
                }
                if (name == "value") return path(node.value);
                if (name == "options") return path(node.options);
                if (name == "enabled") return path(node.enabled);
                if (name == "bind") return path(node.bind);
                if (name == "min") return numberOrPath(node.min);
                if (name == "max") return numberOrPath(node.max);
                if (name == "step") return numberOrPath(node.step);
                if (name == "popup-w") return number(node.popupWidth, true);
                if (name == "popup-h") return number(node.popupHeight, true);
                if (name == "item-h") return number(node.itemHeight, true);
                if (name == "count") {
                    float count = 0.f;
                    if (auto problem = number(count, true); !problem.empty()) return problem;
                    if (count != static_cast<float>(static_cast<int>(count))) return "must be a whole number";
                    node.count = static_cast<int>(count);
                    return {};
                }
                if (name == "cols") {
                    node.columns.clear();
                    std::string_view rest = value;
                    while (!(rest = trim(rest)).empty()) {
                        const auto end = rest.find_first_of(" \t\r\n");
                        const auto token = rest.substr(0, end);
                        if (token == "*") {
                            node.columns.push_back(0.f);
                        } else if (const auto width = readFloat(token); width && *width > 0.f) {
                            node.columns.push_back(*width);
                        } else {
                            return std::format("'{}' is neither a width nor * (a share of what is left)", token);
                        }
                        if (end == std::string_view::npos) break;
                        rest = rest.substr(end);
                    }
                    if (node.columns.empty()) return "lists no columns";
                    return {};
                }
                return "not understood";
            }
        };

        template<std::size_t N>
        std::expected<std::vector<Node>, std::string> children(const tinyxml2::XMLElement& parent,
                                                               const std::array<std::string_view, N>& allowed,
                                                               std::vector<std::string>& warnings) {
            std::vector<Node> nodes;
            for (const auto* xml = parent.FirstChildElement(); xml; xml = xml->NextSiblingElement()) {
                const std::string_view name = xml->Name();
                if (std::ranges::find(allowed, name) == allowed.end()) {
                    return Error(std::format("line {}: <{}> can't go in a <{}> (it holds {})", xml->GetLineNum(), name,
                                             parent.Name(), names(allowed)));
                }
                const auto info = std::ranges::find(elements(), name, &ElementInfo::name);
                auto node = Reader(warnings).element(*xml, *info);
                if (!node) return Error(node.error());
                std::expected<std::vector<Node>, std::string> inner;
                switch (node->kind) {
                    case Kind::Layer: inner = children(*xml, LayerChildren, warnings); break;
                    case Kind::Panel:
                    case Kind::List: inner = children(*xml, PanelChildren, warnings); break;
                    case Kind::Row: inner = children(*xml, RowChildren, warnings); break;
                    default:
                        if (xml->FirstChildElement()) {
                            return Error(std::format("line {}: <{}> can't hold other elements", xml->GetLineNum(), name));
                        }
                        break;
                }
                if (!inner) return Error(inner.error());
                node->children = std::move(*inner);
                nodes.push_back(std::move(*node));
            }
            return nodes;
        }

        void walk(const Node& node, std::vector<const Node*>& lists,
                  const std::function<void(const Node&, const std::vector<const Node*>&)>& visit) {
            visit(node, lists);
            if (node.kind == Kind::List) lists.push_back(&node);
            for (const auto& child : node.children) walk(child, lists, visit);
            if (node.kind == Kind::List) lists.pop_back();
        }
    }

    std::string Path::text() const {
        std::string result = negated ? "!" : "";
        for (std::size_t i = 0; i < keys.size(); ++i) {
            if (i > 0) result += '.';
            result += keys[i];
        }
        return result;
    }

    const Path* Template::single() const {
        if (parts.size() != 1 || !parts[0].literal.empty() || !parts[0].path) return nullptr;
        return &*parts[0].path;
    }

    bool Template::constant() const {
        return std::ranges::none_of(parts, [](const Part& part) { return part.path.has_value(); });
    }

    std::string Template::literal() const {
        std::string result;
        for (const auto& part : parts) result += part.literal;
        return result;
    }

    std::expected<Screen, std::string> parse(const std::string_view xml, const std::string_view name) {
        tinyxml2::XMLDocument document;
        if (document.Parse(xml.data(), xml.size()) != tinyxml2::XML_SUCCESS) {
            return Error(std::format("line {}: not readable XML ({})", document.ErrorLineNum(), document.ErrorStr()));
        }
        const auto* root = document.RootElement();
        if (!root || std::string_view(root->Name()) != "screen") return Error("the file must be one <screen> element");

        Screen screen;
        screen.name = name;
        for (const auto* attribute = root->FirstAttribute(); attribute; attribute = attribute->Next()) {
            if (std::string_view(attribute->Name()) != "name") {
                screen.warnings.push_back(std::format("line {}: <screen> has no attribute '{}' (name); ignored",
                                                      root->GetLineNum(), attribute->Name()));
            } else if (std::string_view(attribute->Value()) != name) {
                screen.warnings.push_back(std::format("line {}: <screen name=\"{}\"> is in the file for '{}'; the file's name counts",
                                                      root->GetLineNum(), attribute->Value(), name));
            }
        }
        auto nodes = children(*root, ScreenChildren, screen.warnings);
        if (!nodes) return Error(nodes.error());
        screen.nodes = std::move(*nodes);
        return screen;
    }

    float usualHeight(const Node& node) {
        switch (node.kind) {
            case Kind::Text: return node.element == "title" ? 34.f : 20.f;
            case Kind::Button: return 40.f;
            case Kind::Slider:
            case Kind::Checkbox:
            case Kind::Combo:
            case Kind::Row: return 32.f;
            case Kind::Rule: return 2.f;
            case Kind::Spacer: return 8.f;
            default: return 0.f;
        }
    }

    void forEach(const Screen& screen, const std::function<void(const Node&, const std::vector<const Node*>&)>& visit) {
        std::vector<const Node*> lists;
        for (const auto& node : screen.nodes) walk(node, lists, visit);
    }

    std::vector<std::string> actions(const Screen& screen) {
        std::vector<std::string> result;
        std::set<std::string, std::less<>> seen;
        forEach(screen, [&](const Node& node, const auto&) {
            if (!node.action.empty() && seen.insert(node.action).second) result.push_back(node.action);
        });
        return result;
    }
}
