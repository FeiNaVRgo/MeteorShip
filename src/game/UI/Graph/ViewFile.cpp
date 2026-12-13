#include "game/UI/Graph/ViewFile.h"

#include <algorithm>
#include <format>
#include <utility>

#include <tinyxml2.h>

#include "game/UI/Graph/Css.h"

namespace ms::ui::graph {
    namespace {
        using Error = std::unexpected<std::string>;

        std::string_view trim(std::string_view text) {
            const auto first = text.find_first_not_of(" \t\r\n");
            if (first == std::string_view::npos) return {};
            return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
        }

        bool isKey(const std::string_view key) {
            return !key.empty() && std::ranges::all_of(key, [](const char c) {
                return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
            });
        }

        // the kinds that hold other nodes
        bool holdsChildren(const Kind kind) {
            switch (kind) {
                case Kind::Pane:
                case Kind::StackPane:
                case Kind::VBox:
                case Kind::HBox:
                case Kind::AnchorPane:
                case Kind::TilePane:
                case Kind::ScrollPane:
                case Kind::Repeat: return true;
                default: return false;
            }
        }

        // the node's own fields an attribute may set
        std::optional<Field> fieldByName(const std::string_view name) {
            if (name == "text") return Field::Text;
            if (name == "value") return Field::Value;
            if (name == "selected") return Field::Selected;
            if (name == "items") return Field::Items;
            if (name == "image") return Field::Image;
            if (name == "tooltip") return Field::Tooltip;
            return std::nullopt;
        }

        class Builder {
            std::vector<std::string>& warnings;

        public:
            explicit Builder(std::vector<std::string>& warnings) : warnings(warnings) {}

            std::expected<std::unique_ptr<Node>, std::string> build(const tinyxml2::XMLElement& xml, const bool root) {
                const std::string_view element = xml.Name();
                const auto kind = kindByName(element);
                if (!kind) {
                    return Error(std::format("line {}: <{}> is not a kind of node (VBox, HBox, StackPane, Label, Button...)",
                                             xml.GetLineNum(), element));
                }
                auto node = std::make_unique<Node>();
                node->kind = *kind;
                node->line = xml.GetLineNum();
                node->viewLine = node->line;
                if (const auto own = kindClass(*kind); !own.empty()) node->classes.emplace_back(own);

                for (const auto* attribute = xml.FirstAttribute(); attribute; attribute = attribute->Next()) {
                    if (auto problem = read(*node, attribute->Name(), attribute->Value(), root); !problem.empty()) {
                        return Error(std::format("line {}: <{}> {}=\"{}\": {}", node->line, element, attribute->Name(),
                                                 attribute->Value(), problem));
                    }
                }
                // <Label>WAVE</Label> is the same as text="WAVE" (text anywhere between its tags)
                std::string content;
                for (const auto* piece = xml.FirstChild(); piece; piece = piece->NextSibling()) {
                    if (const auto* text = piece->ToText()) content += text->Value();
                }
                if (const auto words = trim(content); !words.empty()) {
                    if (holdsChildren(*kind)) {
                        warnings.push_back(std::format("line {}: <{}> shows no text of its own; \"{}\" ignored", node->line, element,
                                                       trim(words)));
                    } else if (auto problem = read(*node, "text", trim(words), false); !problem.empty()) {
                        return Error(std::format("line {}: <{}>'s text: {}", node->line, element, problem));
                    }
                }
                if (node->kind == Kind::Include && node->includeSource.empty()) {
                    return Error(std::format("line {}: <Include> needs source=\"name\", the view file it brings in", node->line));
                }
                if (node->kind == Kind::Repeat && !node->repeatItems) {
                    return Error(std::format("line {}: <Repeat> needs items=\"${{list}}\", the list it repeats for", node->line));
                }

                for (const auto* child = xml.FirstChildElement(); child; child = child->NextSiblingElement()) {
                    // FXML's <children> wrapper holds the same nodes
                    if (std::string_view(child->Name()) == "children") {
                        for (const auto* inner = child->FirstChildElement(); inner; inner = inner->NextSiblingElement()) {
                            if (auto problem = adopt(*node, *inner); !problem.empty()) return Error(problem);
                        }
                        continue;
                    }
                    if (auto problem = adopt(*node, *child); !problem.empty()) return Error(problem);
                }
                if (node->kind == Kind::ScrollPane && node->children.size() > 1) {
                    return Error(std::format("line {}: a <ScrollPane> holds one node (put a VBox in it)", node->line));
                }
                return node;
            }

        private:
            std::string adopt(Node& parent, const tinyxml2::XMLElement& xml) {
                if (!holdsChildren(parent.kind)) {
                    return std::format("line {}: <{}> can't hold other nodes (only panes and Repeat do)", xml.GetLineNum(),
                                       kindName(parent.kind));
                }
                auto child = build(xml, false);
                if (!child) return child.error();
                (*child)->parent = &parent;
                if (parent.kind == Kind::Repeat) parent.repeatTemplate.push_back(std::move(*child));
                else parent.children.push_back(std::move(*child));
                return {};
            }

            // "" when understood, else what is wrong
            std::string read(Node& node, const std::string_view name, const std::string_view value, const bool root) {
                if (name == "fx:id") {
                    if (!isKey(trim(value))) return "an fx:id is letters, digits and _";
                    node.id = trim(value);
                    return {};
                }
                if (name == "fx:controller") {
                    if (!root) {
                        warnings.push_back(std::format("line {}: only the outermost node names the controller; ignored", node.line));
                        return {};
                    }
                    return isKey(trim(value)) ? std::string{} : "a controller's name is letters, digits and _";
                }
                if (name.starts_with("xmlns")) return {};
                if (name == "styleClass" && value.find("${") != std::string_view::npos) {
                    // classes that follow the model: styleClass="pilot-tile ${state}"
                    auto source = parseTemplate(value);
                    if (!source) return source.error();
                    Binding binding;
                    binding.target = Field::StyleClass;
                    binding.source = std::move(*source);
                    node.bindings.push_back(std::move(binding));
                    return {};
                }
                if (name == "styleClass") {
                    std::string_view rest = trim(value);
                    while (!rest.empty()) {
                        const auto end = rest.find_first_of(" \t,");
                        node.classes.emplace_back(rest.substr(0, end));
                        if (end == std::string_view::npos) break;
                        rest = trim(rest.substr(end + 1));
                    }
                    return {};
                }
                if (name == "style") {
                    std::vector<std::string> problems;
                    (void)parseDeclarations(value, problems);
                    for (const auto& problem : problems) warnings.push_back(std::format("line {}: style: {}", node.line, problem));
                    node.inlineStyle = value;
                    return {};
                }
                if (const auto event = eventByXml(name)) {
                    const auto handler = trim(value);
                    if (handler.size() < 2 || handler.front() != '#' || !isKey(handler.substr(1))) {
                        return "an event names the controller's function after a #: onAction=\"#play\"";
                    }
                    node.handlers[static_cast<std::size_t>(*event)] = handler.substr(1);
                    return {};
                }
                if (node.kind == Kind::Include && name == "source") {
                    if (!isKey(trim(value))) return "a view's name is letters, digits and _";
                    node.includeSource = trim(value);
                    return {};
                }
                if (node.kind == Kind::Repeat && name == "items") {
                    const auto bound = parseTemplate(value);
                    if (!bound || !bound->single() || bound->single()->negated) return "a Repeat's items is one ${list}";
                    node.repeatItems = *bound->single();
                    return {};
                }

                const bool bound = value.find("${") != std::string_view::npos;
                const auto field = fieldByName(name);
                const auto* property = field ? nullptr : propByXml(name);
                if (!field && !property) {
                    warnings.push_back(std::format("line {}: <{}> has no property '{}'; ignored", node.line, kindName(node.kind), name));
                    return {};
                }
                if (bound) {
                    auto source = parseTemplate(value);
                    if (!source) return source.error();
                    Binding binding;
                    if (field) binding.target = *field;
                    else binding.target = property->prop;
                    binding.source = std::move(*source);
                    node.bindings.push_back(std::move(binding));
                    return {};
                }
                if (field) return readField(node, *field, value);
                const auto parsed = parseValue(property->type, value);
                if (!parsed) return "can't be read as its kind of value";
                node.setValue(property->prop, *parsed);
                return {};
            }

            static std::string readField(Node& node, const Field field, const std::string_view value) {
                switch (field) {
                    case Field::Text: node.text = value; return {};
                    case Field::Value: {
                        const auto number = parseValue(ValueType::Number, value);
                        if (!number) return "not a number";
                        node.value = std::get<float>(*number);
                        return {};
                    }
                    case Field::Selected: {
                        const auto truth = parseValue(ValueType::Boolean, value);
                        if (!truth) return "must be true or false";
                        node.selected = std::get<bool>(*truth);
                        return {};
                    }
                    case Field::Items: {
                        node.items.clear();
                        std::string_view rest = value;
                        while (true) {
                            const auto end = rest.find(',');
                            node.items.emplace_back(trim(rest.substr(0, end)));
                            if (end == std::string_view::npos) break;
                            rest = rest.substr(end + 1);
                        }
                        return {};
                    }
                    case Field::Image: node.image = std::string(trim(value)); return {};
                    case Field::Tooltip: node.tooltip = value; return {};
                    case Field::StyleClass: return {};
                }
                return {};
            }
        };
    }

    std::optional<Path> parsePath(std::string_view text) {
        text = trim(text);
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

    std::expected<Template, std::string> parseTemplate(const std::string_view text) {
        Template result;
        std::string literal;
        std::size_t at = 0;
        while (at < text.size()) {
            const auto open = text.find("${", at);
            if (open == std::string_view::npos) {
                literal += text.substr(at);
                break;
            }
            literal += text.substr(at, open - at);
            const auto close = text.find('}', open);
            if (close == std::string_view::npos) return Error(std::format("'${{' without '}}' in \"{}\"", text));
            auto path = parsePath(text.substr(open + 2, close - open - 2));
            if (!path) {
                return Error(std::format("\"{}\" names nothing (names of letters, digits and _, joined by dots)",
                                         text.substr(open, close - open + 1)));
            }
            result.parts.push_back({std::move(literal), std::move(path)});
            literal.clear();
            at = close + 1;
        }
        if (!literal.empty() || result.parts.empty()) result.parts.push_back({std::move(literal), std::nullopt});
        return result;
    }

    std::expected<ViewFile, std::string> parseView(const std::string_view xml, const std::string_view name) {
        tinyxml2::XMLDocument document;
        if (document.Parse(xml.data(), xml.size()) != tinyxml2::XML_SUCCESS) {
            return Error(std::format("line {}: not readable XML ({})", document.ErrorLineNum(), document.ErrorStr()));
        }
        const auto* rootElement = document.RootElement();
        if (!rootElement) return Error("the file holds no node");
        ViewFile view;
        view.name = name;
        view.controller = name;
        if (const char* controller = rootElement->Attribute("fx:controller")) view.controller = trim(controller);
        auto root = Builder(view.warnings).build(*rootElement, true);
        if (!root) return Error(root.error());
        view.root = std::move(*root);
        return view;
    }
}
