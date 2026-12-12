#include "game/UI/Graph/Css.h"

#include <algorithm>
#include <format>
#include <tuple>

namespace ms::ui::graph {
    namespace {
        std::string_view trim(std::string_view text) {
            const auto first = text.find_first_not_of(" \t\r\n");
            if (first == std::string_view::npos) return {};
            return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
        }

        // the text with /* comments */ blanked out (newlines kept, so line numbers stay right)
        std::string withoutComments(const std::string_view css) {
            std::string out(css);
            for (std::size_t at = out.find("/*"); at != std::string::npos; at = out.find("/*", at)) {
                const auto end = out.find("*/", at + 2);
                const auto stop = end == std::string::npos ? out.size() : end + 2;
                for (auto i = at; i < stop; ++i) {
                    if (out[i] != '\n') out[i] = ' ';
                }
                at = stop;
            }
            return out;
        }

        int lineAt(const std::string_view text, const std::size_t offset) {
            return 1 + static_cast<int>(std::count(text.begin(), text.begin() + static_cast<std::ptrdiff_t>(std::min(offset, text.size())), '\n'));
        }

        std::uint8_t pseudoBit(const std::string_view name) {
            if (name == "hover") return PseudoState::Hover;
            if (name == "pressed" || name == "armed") return PseudoState::Pressed;
            if (name == "disabled") return PseudoState::Disabled;
            if (name == "selected") return PseudoState::Selected;
            if (name == "focused") return PseudoState::Focused;
            if (name == "showing") return PseudoState::Showing;
            return 0;
        }

        bool isNameChar(const char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
        }

        // "Button.secondary:hover" -> its parts; false when it can't be read
        bool readCompound(std::string_view text, Selector::Compound& out, int& specificity, std::string& problem) {
            std::size_t at = 0;
            const auto name = [&] {
                const auto start = at;
                while (at < text.size() && isNameChar(text[at])) ++at;
                return std::string(text.substr(start, at - start));
            };
            if (at < text.size() && (isNameChar(text[at]) || text[at] == '*')) {
                if (text[at] == '*') {
                    ++at;
                } else {
                    out.type = name();
                    if (!kindByName(out.type)) {
                        problem = std::format("'{}' is not a kind of node (Label, Button, VBox...)", out.type);
                        return false;
                    }
                    specificity += 1;
                }
            }
            while (at < text.size()) {
                const char sign = text[at++];
                const auto word = name();
                if (word.empty()) {
                    problem = std::format("'{}' must be followed by a name", sign);
                    return false;
                }
                if (sign == '#') {
                    out.id = word;
                    specificity += 10000;
                } else if (sign == '.') {
                    out.classes.push_back(word);
                    specificity += 100;
                } else if (sign == ':') {
                    const auto bit = pseudoBit(word);
                    if (bit == 0) {
                        problem = std::format(":{} is not a pseudo-class (hover, pressed, disabled, selected, focused, showing)", word);
                        return false;
                    }
                    out.pseudo |= bit;
                    specificity += 100;
                } else {
                    problem = std::format("'{}' can't be read here", sign);
                    return false;
                }
            }
            return true;
        }

        std::optional<Selector> readSelector(const std::string_view text, std::string& problem) {
            Selector selector;
            std::string_view rest = trim(text);
            while (!rest.empty()) {
                const auto end = rest.find_first_of(" \t\r\n>");
                Selector::Compound compound;
                if (!readCompound(rest.substr(0, end), compound, selector.specificity, problem)) return std::nullopt;
                selector.parts.push_back(std::move(compound));
                if (end == std::string_view::npos) break;
                rest = trim(rest.substr(end));
                // a child combinator reads as "inside", which is close enough here
                if (!rest.empty() && rest.front() == '>') rest = trim(rest.substr(1));
            }
            if (selector.parts.empty()) {
                problem = "an empty selector";
                return std::nullopt;
            }
            return selector;
        }

        bool compoundMatches(const Selector::Compound& part, const Node& node) {
            if (!part.type.empty() && kindName(node.kind) != part.type) return false;
            if (!part.id.empty() && node.id != part.id) return false;
            for (const auto& name : part.classes) {
                if (!node.hasClass(name)) return false;
            }
            return (stateOf(node) & part.pseudo) == part.pseudo;
        }

        void style(Node& node, const std::vector<const Stylesheet*>& sheets) {
            node.styled.fill(Value{});
            // every matching declaration with what decides between them
            struct Match {
                int specificity;
                std::size_t sheet;
                std::size_t rule;
                const Declaration* declaration;
            };
            std::vector<Match> found;
            for (std::size_t s = 0; s < sheets.size(); ++s) {
                const auto& rules = sheets[s]->rules;
                for (std::size_t r = 0; r < rules.size(); ++r) {
                    int best = -1;
                    for (const auto& selector : rules[r].selectors) {
                        if (selector.specificity > best && matches(selector, node)) best = selector.specificity;
                    }
                    if (best < 0) continue;
                    for (const auto& declaration : rules[r].declarations) found.push_back({best, s, r, &declaration});
                }
            }
            std::ranges::stable_sort(found, [](const Match& a, const Match& b) {
                return std::tie(a.specificity, a.sheet, a.rule) < std::tie(b.specificity, b.sheet, b.rule);
            });
            for (const auto& match : found) node.styled[static_cast<std::size_t>(match.declaration->prop)] = match.declaration->value;
            if (!node.inlineStyle.empty()) {
                std::vector<std::string> ignored;
                for (const auto& declaration : parseDeclarations(node.inlineStyle, ignored)) {
                    node.styled[static_cast<std::size_t>(declaration.prop)] = declaration.value;
                }
            }
            node.styleDirty = false;
        }
    }

    std::vector<Declaration> parseDeclarations(const std::string_view text, std::vector<std::string>& warnings) {
        std::vector<Declaration> out;
        std::string_view rest = text;
        while (!rest.empty()) {
            const auto end = rest.find(';');
            const auto entry = trim(rest.substr(0, end));
            rest = end == std::string_view::npos ? std::string_view{} : rest.substr(end + 1);
            if (entry.empty()) continue;
            const auto colon = entry.find(':');
            if (colon == std::string_view::npos) {
                warnings.push_back(std::format("\"{}\" has no ':'", entry));
                continue;
            }
            const auto name = trim(entry.substr(0, colon));
            const auto value = trim(entry.substr(colon + 1));
            const auto* property = propByCss(name);
            if (!property) {
                warnings.push_back(std::format("{} is not a property the UI knows", name));
                continue;
            }
            const auto parsed = parseValue(property->type, value);
            if (!parsed) {
                warnings.push_back(std::format("{}: \"{}\" can't be read", name, value));
                continue;
            }
            out.push_back({property->prop, *parsed});
        }
        return out;
    }

    Stylesheet parseStylesheet(const std::string_view source, std::vector<std::string>& warnings) {
        const auto css = withoutComments(source);
        const std::string_view text = css;
        Stylesheet sheet;
        std::size_t at = 0;
        while (at < text.size()) {
            const auto open = text.find('{', at);
            if (open == std::string_view::npos) {
                if (!trim(text.substr(at)).empty()) warnings.push_back(std::format("line {}: text after the last rule", lineAt(text, at)));
                break;
            }
            const auto close = text.find('}', open);
            if (close == std::string_view::npos) {
                warnings.push_back(std::format("line {}: '{{' is never closed", lineAt(text, open)));
                break;
            }
            Rule rule;
            const auto selectors = text.substr(at, open - at);
            std::size_t start = 0;
            while (start <= selectors.size()) {
                const auto comma = selectors.find(',', start);
                const auto piece = selectors.substr(start, comma == std::string_view::npos ? std::string_view::npos : comma - start);
                std::string problem;
                if (const auto selector = readSelector(piece, problem)) rule.selectors.push_back(*selector);
                else warnings.push_back(std::format("line {}: \"{}\": {}", lineAt(text, at), trim(piece), problem));
                if (comma == std::string_view::npos) break;
                start = comma + 1;
            }
            std::vector<std::string> problems;
            rule.declarations = parseDeclarations(text.substr(open + 1, close - open - 1), problems);
            for (const auto& problem : problems) warnings.push_back(std::format("line {}: {}", lineAt(text, open), problem));
            if (!rule.selectors.empty()) sheet.rules.push_back(std::move(rule));
            at = close + 1;
        }
        return sheet;
    }

    std::uint8_t stateOf(const Node& node) {
        std::uint8_t state = node.pseudo;
        if (node.disabled()) state |= PseudoState::Disabled;
        if (node.selected) state |= PseudoState::Selected;
        return state;
    }

    bool matches(const Selector& selector, const Node& node) {
        if (selector.parts.empty() || !compoundMatches(selector.parts.back(), node)) return false;
        // the rest, outward: each inside the one before it
        const Node* ancestor = node.parent;
        for (auto part = selector.parts.size() - 1; part-- > 0;) {
            while (ancestor && !compoundMatches(selector.parts[part], *ancestor)) ancestor = ancestor->parent;
            if (!ancestor) return false;
            ancestor = ancestor->parent;
        }
        return true;
    }

    void applyStyles(Node& root, const std::vector<const Stylesheet*>& sheets) {
        if (root.styleDirty) style(root, sheets);
        for (auto& child : root.children) applyStyles(*child, sheets);
    }
}
