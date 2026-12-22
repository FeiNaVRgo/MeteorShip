#include "ui_editor/ViewDocument.h"

#include <algorithm>
#include <charconv>
#include <format>
#include <functional>

namespace ms::ui_editor {
    namespace {
        // an attribute the editor added goes onto a new line past this column
        constexpr std::size_t WrapColumn = 130;
        constexpr int IndentStep = 2;

        bool isSpace(const char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

        bool blank(const std::string_view text) { return std::ranges::all_of(text, isSpace); }

        std::string_view trim(std::string_view text) {
            while (!text.empty() && isSpace(text.front())) text.remove_prefix(1);
            while (!text.empty() && isSpace(text.back())) text.remove_suffix(1);
            return text;
        }

        void replaceAll(std::string& text, const std::string_view what, const std::string_view with) {
            std::string out;
            out.reserve(text.size());
            std::size_t from = 0;
            for (auto at = text.find(what); at != std::string::npos; at = text.find(what, from)) {
                out.append(text, from, at - from).append(with);
                from = at + what.size();
            }
            text = std::move(out.append(text, from));
        }

        void appendUtf8(std::string& out, const std::uint32_t code) {
            if (code < 0x80) {
                out += static_cast<char>(code);
            } else if (code < 0x800) {
                out += static_cast<char>(0xC0 | (code >> 6));
                out += static_cast<char>(0x80 | (code & 0x3F));
            } else if (code < 0x10000) {
                out += static_cast<char>(0xE0 | (code >> 12));
                out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
                out += static_cast<char>(0x80 | (code & 0x3F));
            } else {
                out += static_cast<char>(0xF0 | (code >> 18));
                out += static_cast<char>(0x80 | ((code >> 12) & 0x3F));
                out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
                out += static_cast<char>(0x80 | (code & 0x3F));
            }
        }

        std::string decode(const std::string_view text) {
            std::string out;
            out.reserve(text.size());
            for (std::size_t i = 0; i < text.size(); ++i) {
                if (text[i] != '&') {
                    out += text[i];
                    continue;
                }
                const auto end = text.find(';', i);
                if (end == std::string_view::npos) {
                    out += text[i];
                    continue;
                }
                const auto entity = text.substr(i + 1, end - i - 1);
                if (entity == "lt") out += '<';
                else if (entity == "gt") out += '>';
                else if (entity == "amp") out += '&';
                else if (entity == "quot") out += '"';
                else if (entity == "apos") out += '\'';
                else if (entity.starts_with('#')) {
                    std::uint32_t code = 0;
                    const bool hex = entity.size() > 1 && (entity[1] == 'x' || entity[1] == 'X');
                    const auto digits = entity.substr(hex ? 2 : 1);
                    const auto [ptr, error] = std::from_chars(digits.data(), digits.data() + digits.size(), code, hex ? 16 : 10);
                    if (error != std::errc{} || ptr != digits.data() + digits.size()) {
                        out += text.substr(i, end - i + 1);
                    } else {
                        appendUtf8(out, code);
                    }
                } else {
                    out += text.substr(i, end - i + 1);
                }
                i = end;
            }
            return out;
        }

        std::string encode(const std::string_view text, const bool attribute) {
            std::string out;
            out.reserve(text.size());
            for (const char c : text) {
                if (c == '&') out += "&amp;";
                else if (c == '<') out += "&lt;";
                else if (c == '"' && attribute) out += "&quot;";
                else out += c;
            }
            return out;
        }

        class Reader {
        public:
            explicit Reader(const std::string_view text) : text(text) {}

            std::string_view text;
            std::size_t at = 0;
            int line = 1;
            std::size_t lineStart = 0;

            [[nodiscard]] bool done() const { return at >= text.size(); }
            [[nodiscard]] std::size_t column() const { return at - lineStart; }
            [[nodiscard]] bool startsWith(const std::string_view what) const { return text.substr(at).starts_with(what); }

            void advance(std::size_t count) {
                while (count-- > 0 && at < text.size()) {
                    if (text[at] == '\n') {
                        ++line;
                        lineStart = at + 1;
                    }
                    ++at;
                }
            }

            // everything up to `what` (not found: up to the end)
            std::string_view until(const std::string_view what) {
                const auto end = text.find(what, at);
                const auto stop = end == std::string_view::npos ? text.size() : end;
                const auto piece = text.substr(at, stop - at);
                advance(piece.size());
                return piece;
            }

            std::string_view spaces() {
                const auto start = at;
                while (!done() && isSpace(text[at])) advance(1);
                return text.substr(start, at - start);
            }

            std::string_view name() {
                const auto start = at;
                while (!done() && !isSpace(text[at]) && text[at] != '=' && text[at] != '>' && text[at] != '/' && text[at] != '<') advance(1);
                return text.substr(start, at - start);
            }
        };

        using Error = std::unexpected<std::string>;

        // what the whitespace before a node says of where it goes (the file's first node starts a line)
        void place(XmlNode& node, const std::string_view whitespace, const bool fileStart) {
            const auto lines = std::ranges::count(whitespace, '\n');
            node.blankLines = lines > 1 ? static_cast<int>(lines - 1) : 0;
            node.sameLine = lines == 0 && !fileStart;
            if (node.sameLine) node.gap = whitespace;
        }

        std::expected<void, std::string> readChildren(Reader& in, XmlNode* parent, std::vector<std::unique_ptr<XmlNode>>& into,
                                                      std::string* declaration, bool& finalNewline);

        std::expected<std::unique_ptr<XmlNode>, std::string> readElement(Reader& in, bool& finalNewline) {
            auto node = std::make_unique<XmlNode>();
            const auto startColumn = in.column();
            const int startLine = in.line;
            in.advance(1); // <
            node->name = in.name();
            if (node->name.empty()) return Error(std::format("line {}: a '<' with no element's name after it", startLine));
            while (true) {
                const auto before = in.spaces();
                if (in.done()) return Error(std::format("line {}: <{}> is never closed", startLine, node->name));
                if (in.startsWith("/>")) {
                    in.advance(2);
                    return node;
                }
                if (in.startsWith(">")) {
                    in.advance(1);
                    break;
                }
                XmlNode::Attribute attribute;
                const auto column = in.column();
                attribute.name = in.name();
                if (attribute.name.empty()) return Error(std::format("line {}: <{}> has something that isn't an attribute", in.line, node->name));
                in.spaces();
                if (!in.startsWith("=")) return Error(std::format("line {}: {} has no '=' and value", in.line, attribute.name));
                in.advance(1);
                in.spaces();
                if (in.done() || (in.text[in.at] != '"' && in.text[in.at] != '\'')) {
                    return Error(std::format("line {}: {}'s value isn't in quotes", in.line, attribute.name));
                }
                const char quote = in.text[in.at];
                in.advance(1);
                const auto end = in.text.find(quote, in.at);
                if (end == std::string_view::npos) return Error(std::format("line {}: {}'s value never ends", in.line, attribute.name));
                attribute.raw = in.text.substr(in.at, end - in.at);
                attribute.value = decode(attribute.raw);
                in.advance(end - in.at + 1);
                const bool broken = before.find('\n') != std::string_view::npos;
                attribute.lineBreak = broken ? XmlNode::Break::Yes : XmlNode::Break::No;
                if (broken) attribute.column = static_cast<int>(column) - static_cast<int>(startColumn);
                node->attributes.push_back(std::move(attribute));
            }
            // only words between its tags: kept exactly as written
            if (const auto close = in.text.find('<', in.at); close != std::string_view::npos && in.text.substr(close).starts_with("</")) {
                const auto content = in.text.substr(in.at, close - in.at);
                if (!blank(content)) {
                    auto words = std::make_unique<XmlNode>();
                    words->type = XmlNode::Type::Text;
                    words->raw = content;
                    words->name = decode(trim(content));
                    words->parent = node.get();
                    node->children.push_back(std::move(words));
                    in.advance(content.size());
                }
            }
            if (auto read = readChildren(in, node.get(), node->children, nullptr, finalNewline); !read) return Error(read.error());
            return node;
        }

        // the nodes up to the parent's end tag (or the file's end, for the top)
        std::expected<void, std::string> readChildren(Reader& in, XmlNode* parent, std::vector<std::unique_ptr<XmlNode>>& into,
                                                      std::string* declaration, bool& finalNewline) {
            // only the file's very first node starts a line whatever came before it
            bool first = parent == nullptr && into.empty();
            while (true) {
                const auto chunk = in.until("<");
                std::string_view whitespace = chunk;
                if (!blank(chunk)) {
                    // words among other nodes
                    auto words = std::make_unique<XmlNode>();
                    words->type = XmlNode::Type::Text;
                    place(*words, chunk.substr(0, chunk.find_first_not_of(" \t\r\n")), first);
                    words->raw = trim(chunk);
                    words->name = decode(words->raw);
                    words->parent = parent;
                    into.push_back(std::move(words));
                    first = false;
                    whitespace = chunk.substr(chunk.find_last_not_of(" \t\r\n") + 1);
                }
                if (in.done()) {
                    if (parent) return Error(std::format("<{}> is never closed", parent->name));
                    finalNewline = whitespace.find('\n') != std::string_view::npos;
                    return {};
                }
                if (in.startsWith("</")) {
                    if (!parent) return Error(std::format("line {}: an end tag with nothing to end", in.line));
                    in.advance(2);
                    const auto name = in.name();
                    in.spaces();
                    if (name != parent->name || !in.startsWith(">")) {
                        return Error(std::format("line {}: </{}> where </{}> was expected", in.line, name, parent->name));
                    }
                    in.advance(1);
                    parent->endOnSameLine = !into.empty() && whitespace.find('\n') == std::string_view::npos;
                    const auto lines = std::ranges::count(whitespace, '\n');
                    parent->endBlankLines = lines > 1 ? static_cast<int>(lines - 1) : 0;
                    return {};
                }
                if (in.startsWith("<!--")) {
                    auto comment = std::make_unique<XmlNode>();
                    comment->type = XmlNode::Type::Comment;
                    place(*comment, whitespace, first);
                    in.advance(4);
                    comment->name = in.until("-->");
                    if (in.done()) return Error("a comment is never closed (-->)");
                    in.advance(3);
                    comment->parent = parent;
                    into.push_back(std::move(comment));
                    first = false;
                    continue;
                }
                if (in.startsWith("<?")) {
                    if (!declaration || !into.empty() || !declaration->empty()) {
                        return Error(std::format("line {}: <?...?> is only read at the very start", in.line));
                    }
                    const auto start = in.at;
                    in.until("?>");
                    in.advance(2);
                    *declaration = in.text.substr(start, in.at - start);
                    continue;
                }
                if (in.startsWith("<!")) return Error(std::format("line {}: <!DOCTYPE> and <![CDATA[ aren't read", in.line));
                auto element = readElement(in, finalNewline);
                if (!element) return Error(element.error());
                place(**element, whitespace, first);
                (*element)->parent = parent;
                into.push_back(std::move(*element));
                first = false;
            }
        }

        class Writer {
        public:
            std::string out;
            int line = 1;
            std::size_t lineStart = 0;
            // the preview's text: every node on a line of its own, its line noted
            std::vector<XmlNode*>* byLine = nullptr;

            void put(const std::string_view text) {
                for (const char c : text) {
                    out += c;
                    if (c == '\n') {
                        ++line;
                        lineStart = out.size();
                    }
                }
            }
            [[nodiscard]] std::size_t column() const { return out.size() - lineStart; }

            void node(XmlNode& node, const int depth) {
                const bool sameLine = node.sameLine && !byLine;
                if (!out.empty()) {
                    if (sameLine) {
                        put(node.gap);
                    } else {
                        put("\n");
                        for (int i = 0; i < node.blankLines; ++i) put("\n");
                    }
                }
                if (out.empty() || !sameLine) put(std::string(static_cast<std::size_t>(depth * IndentStep), ' '));
                if (byLine) node.line = line;
                switch (node.type) {
                    case XmlNode::Type::Comment:
                        put("<!--");
                        put(node.name);
                        put("-->");
                        return;
                    case XmlNode::Type::Text:
                        put(node.raw.empty() ? encode(node.name, false) : node.raw);
                        return;
                    case XmlNode::Type::Element: break;
                }
                if (byLine) {
                    if (byLine->size() <= static_cast<std::size_t>(line)) byLine->resize(static_cast<std::size_t>(line) + 1, nullptr);
                    if (!(*byLine)[static_cast<std::size_t>(line)]) (*byLine)[static_cast<std::size_t>(line)] = &node;
                }
                const auto start = column();
                put("<");
                put(node.name);
                for (std::size_t i = 0; i < node.attributes.size(); ++i) {
                    const auto& attribute = node.attributes[i];
                    const auto piece = std::format("{}=\"{}\"", attribute.name, attribute.raw.empty() ? encode(attribute.value, true) : attribute.raw);
                    bool broken = attribute.lineBreak == XmlNode::Break::Yes;
                    int at = attribute.column;
                    if (attribute.lineBreak == XmlNode::Break::Auto && i > 0 && column() + 1 + piece.size() > WrapColumn) {
                        broken = true;
                        // under the first attribute
                        at = static_cast<int>(node.name.size()) + 2;
                    }
                    if (broken) {
                        put("\n");
                        put(std::string(start + static_cast<std::size_t>(std::max(0, at)), ' '));
                    } else {
                        put(" ");
                    }
                    put(piece);
                }
                if (node.children.empty()) {
                    put("/>");
                    return;
                }
                if (node.children.size() == 1 && node.children.front()->type == XmlNode::Type::Text) {
                    const auto& words = *node.children.front();
                    put(">");
                    put(words.raw.empty() ? encode(words.name, false) : words.raw);
                    put("</");
                    put(node.name);
                    put(">");
                    return;
                }
                put(">");
                for (auto& child : node.children) this->node(*child, depth + 1);
                if (!node.endOnSameLine || byLine) {
                    put("\n");
                    for (int i = 0; i < node.endBlankLines; ++i) put("\n");
                    put(std::string(static_cast<std::size_t>(depth * IndentStep), ' '));
                }
                put("</");
                put(node.name);
                put(">");
            }
        };

        void eachNode(XmlNode& node, const std::function<void(XmlNode&)>& visit) {
            visit(node);
            for (auto& child : node.children) eachNode(*child, visit);
        }
    }

    // ---- XmlNode ----

    const XmlNode::Attribute* XmlNode::attribute(const std::string_view key) const {
        for (const auto& entry : attributes) {
            if (entry.name == key) return &entry;
        }
        return nullptr;
    }

    std::string XmlNode::get(const std::string_view key) const {
        const auto* found = attribute(key);
        return found ? found->value : std::string{};
    }

    void XmlNode::set(const std::string_view key, std::string value) {
        for (auto& entry : attributes) {
            if (entry.name != key) continue;
            if (entry.value != value) {
                entry.value = std::move(value);
                entry.raw.clear();
            }
            return;
        }
        attributes.push_back({.name = std::string(key), .value = std::move(value), .raw = {}, .lineBreak = Break::Auto, .column = 0});
    }

    bool XmlNode::erase(const std::string_view key) {
        return std::erase_if(attributes, [&](const Attribute& entry) { return entry.name == key; }) > 0;
    }

    std::vector<XmlNode*> XmlNode::elements() const {
        std::vector<XmlNode*> result;
        for (const auto& child : children) {
            if (child->isElement()) result.push_back(child.get());
        }
        return result;
    }

    XmlNode* XmlNode::textChild() const {
        for (const auto& child : children) {
            if (child->type == Type::Text) return child.get();
        }
        return nullptr;
    }

    std::size_t XmlNode::index() const {
        if (!parent) return 0;
        for (std::size_t i = 0; i < parent->children.size(); ++i) {
            if (parent->children[i].get() == this) return i;
        }
        return 0;
    }

    std::unique_ptr<XmlNode> copyNode(const XmlNode& node) {
        auto copy = std::make_unique<XmlNode>();
        copy->type = node.type;
        copy->name = node.name;
        copy->raw = node.raw;
        copy->attributes = node.attributes;
        copy->blankLines = node.blankLines;
        copy->sameLine = node.sameLine;
        copy->gap = node.gap;
        copy->endOnSameLine = node.endOnSameLine;
        copy->endBlankLines = node.endBlankLines;
        for (const auto& child : node.children) {
            auto inner = copyNode(*child);
            inner->parent = copy.get();
            copy->children.push_back(std::move(inner));
        }
        return copy;
    }

    std::string nodeText(const XmlNode& node) {
        auto copy = copyNode(node);
        copy->blankLines = 0;
        copy->sameLine = false;
        Writer writer;
        writer.node(*copy, 0);
        return std::move(writer.out);
    }

    std::unique_ptr<XmlNode> nodeFromText(const std::string_view text) {
        auto document = ViewDocument::parse(text);
        if (!document) return nullptr;
        const auto* root = document->root();
        if (!root) return nullptr;
        auto copy = copyNode(*root);
        copy->blankLines = 0;
        return copy;
    }

    std::unique_ptr<XmlNode> makeElement(std::string tag) {
        auto node = std::make_unique<XmlNode>();
        node->name = std::move(tag);
        return node;
    }

    bool contains(const XmlNode& ancestor, const XmlNode& node) {
        for (const XmlNode* at = &node; at; at = at->parent) {
            if (at == &ancestor) return true;
        }
        return false;
    }

    // ---- ViewDocument ----

    std::expected<ViewDocument, std::string> ViewDocument::parse(std::string_view text) {
        if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
        ViewDocument document;
        // read with its lines ending in \n alone; write puts the \r back
        const auto firstBreak = text.find('\n');
        document.crlf = firstBreak != std::string_view::npos && firstBreak > 0 && text[firstBreak - 1] == '\r';
        std::string lines(text);
        if (document.crlf) replaceAll(lines, "\r\n", "\n");
        Reader in(lines);
        if (auto read = readChildren(in, nullptr, document.top, &document.declaration, document.finalNewline); !read) {
            return Error(read.error());
        }
        const auto roots = std::ranges::count_if(document.top, [](const auto& node) { return node->isElement(); });
        if (roots == 0) return Error("the file holds no element");
        if (roots > 1) return Error("the file holds more than one outermost element");
        if (std::ranges::any_of(document.top, [](const auto& node) { return node->type == XmlNode::Type::Text; })) {
            return Error("words outside the outermost element");
        }
        return document;
    }

    std::string ViewDocument::write() const {
        Writer writer;
        if (!declaration.empty()) writer.put(declaration);
        for (const auto& node : top) writer.node(*node, 0);
        if (finalNewline) writer.put("\n");
        if (crlf) replaceAll(writer.out, "\n", "\r\n");
        return std::move(writer.out);
    }

    std::string ViewDocument::previewText() {
        Writer writer;
        byLine.clear();
        writer.byLine = &byLine;
        if (!declaration.empty()) writer.put(declaration);
        for (const auto& node : top) writer.node(*node, 0);
        writer.put("\n");
        return std::move(writer.out);
    }

    XmlNode* ViewDocument::root() const {
        for (const auto& node : top) {
            if (node->isElement()) return node.get();
        }
        return nullptr;
    }

    XmlNode* ViewDocument::elementAt(const int line) const {
        if (line <= 0 || static_cast<std::size_t>(line) >= byLine.size()) return nullptr;
        return byLine[static_cast<std::size_t>(line)];
    }

    std::vector<std::size_t> ViewDocument::pathOf(const XmlNode* node) const {
        std::vector<std::size_t> path;
        for (const XmlNode* at = node; at; at = at->parent) {
            if (at->parent) {
                path.push_back(at->index());
                continue;
            }
            for (std::size_t i = 0; i < top.size(); ++i) {
                if (top[i].get() == at) path.push_back(i);
            }
        }
        std::ranges::reverse(path);
        return path;
    }

    XmlNode* ViewDocument::atPath(const std::vector<std::size_t>& path) const {
        if (path.empty() || path.front() >= top.size()) return nullptr;
        XmlNode* node = top[path.front()].get();
        for (std::size_t i = 1; i < path.size(); ++i) {
            if (path[i] >= node->children.size()) return node;
            node = node->children[path[i]].get();
        }
        return node;
    }

    std::unique_ptr<XmlNode> ViewDocument::detach(XmlNode& node) {
        if (!node.parent) return nullptr;
        XmlNode& parent = *node.parent;
        auto& siblings = parent.children;
        const auto found = std::ranges::find_if(siblings, [&](const auto& child) { return child.get() == &node; });
        if (found == siblings.end()) return nullptr;
        const auto at = static_cast<std::size_t>(found - siblings.begin());
        auto taken = std::move(*found);
        siblings.erase(found);
        taken->parent = nullptr;
        // what followed it keeps a line of its own
        if (at < siblings.size() && siblings[at]->sameLine && !taken->sameLine) {
            siblings[at]->sameLine = false;
            siblings[at]->gap.clear();
        }
        // a parent left empty is written <X/>; one whose last child went closes on its own line
        if (at == siblings.size()) parent.endOnSameLine = false;
        return taken;
    }

    XmlNode& ViewDocument::insert(XmlNode& parent, std::size_t at, std::unique_ptr<XmlNode> node) {
        at = std::min(at, parent.children.size());
        node->parent = &parent;
        // moved in, it starts a line of its own
        node->sameLine = false;
        node->gap.clear();
        if (at == parent.children.size()) parent.endOnSameLine = false;
        auto& placed = *parent.children.insert(parent.children.begin() + static_cast<std::ptrdiff_t>(at), std::move(node));
        return *placed;
    }
}
