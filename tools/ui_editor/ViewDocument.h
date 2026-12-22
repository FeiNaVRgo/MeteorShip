#ifndef METEORSHIP_UI_EDITOR_VIEWDOCUMENT_H
#define METEORSHIP_UI_EDITOR_VIEWDOCUMENT_H

// A view file (assets/screens/<name>.xml) as the UI editor edits it: its elements,
// attributes, comments and text, with the file's own formatting kept (blank lines, attributes
// wrapped onto further lines, comments, how its lines end), so saving an edit changes only what
// was edited.
//
// The preview is made from a copy of the text with each element on a line of its own, so an
// element's `line` there names it: the stage's nodes carry that line (ui::graph::Node::viewLine),
// which is how a node in the preview finds its element.

#include <cstddef>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace ms::ui_editor {
    struct XmlNode {
        enum class Type { Element, Comment, Text };
        // where an attribute goes when written: on the line before it, on a line of its own, or
        // (one the editor added) on a new line only when the line would get too long
        enum class Break { No, Yes, Auto };

        struct Attribute {
            std::string name;
            std::string value; // decoded
            std::string raw;   // as the file wrote it (entities kept); empty once the value changed
            Break lineBreak = Break::Auto;
            int column = 0;    // a broken one: its column, counted from the element's '<'
        };

        Type type = Type::Element;
        std::string name; // an element's tag; a comment's words (between <!-- -->); a text's words (decoded)
        std::string raw;  // a text as written; empty once it changed
        std::vector<Attribute> attributes;
        std::vector<std::unique_ptr<XmlNode>> children;
        XmlNode* parent = nullptr;

        // ---- formatting kept from the file ----
        int blankLines = 0;          // blank lines before it
        bool sameLine = false;       // on the line where what came before ended...
        std::string gap;             // ...after these spaces
        bool endOnSameLine = false;  // an element with children: its end tag right after the last child
        int endBlankLines = 0;       // blank lines before its end tag
        int line = 0;                // where it starts in the preview's text (ViewDocument::previewText)

        [[nodiscard]] bool isElement() const { return type == Type::Element; }
        [[nodiscard]] const Attribute* attribute(std::string_view key) const;
        [[nodiscard]] bool has(std::string_view key) const { return attribute(key) != nullptr; }
        // the attribute's value, or "" without it
        [[nodiscard]] std::string get(std::string_view key) const;
        // changes it where it is, or adds it at the end
        void set(std::string_view key, std::string value);
        bool erase(std::string_view key);
        // its children that are elements
        [[nodiscard]] std::vector<XmlNode*> elements() const;
        // the words between its tags (<Label>WAVE</Label>), when it holds only words
        [[nodiscard]] XmlNode* textChild() const;
        // its place among its parent's children
        [[nodiscard]] std::size_t index() const;
    };

    // a deep copy (the copy's parent unset)
    [[nodiscard]] std::unique_ptr<XmlNode> copyNode(const XmlNode& node);
    // the node alone as XML (to copy it), and back (to paste it): the outermost element of the text
    [[nodiscard]] std::string nodeText(const XmlNode& node);
    [[nodiscard]] std::unique_ptr<XmlNode> nodeFromText(std::string_view text);
    [[nodiscard]] std::unique_ptr<XmlNode> makeElement(std::string tag);

    class ViewDocument {
    public:
        // the text read; the error ("line 4: ...") when it isn't XML this editor reads
        [[nodiscard]] static std::expected<ViewDocument, std::string> parse(std::string_view text);

        // the text to save
        [[nodiscard]] std::string write() const;
        // the text for the preview's stage: the same, but every element on a line of its own; sets
        // every node's line, so a node of the stage finds its element by its line (elementAt)
        [[nodiscard]] std::string previewText();

        // the outermost element (nullptr in an empty document)
        [[nodiscard]] XmlNode* root() const;
        // the element that starts on this line of the preview's text
        [[nodiscard]] XmlNode* elementAt(int line) const;

        // ---- a node's place, kept across undo (which reads the document again) ----
        [[nodiscard]] std::vector<std::size_t> pathOf(const XmlNode* node) const;
        [[nodiscard]] XmlNode* atPath(const std::vector<std::size_t>& path) const;

        // ---- edits ----
        // takes the node out of its parent (never the outermost element)
        std::unique_ptr<XmlNode> detach(XmlNode& node);
        // puts it among parent's children at `at` (clamped)
        XmlNode& insert(XmlNode& parent, std::size_t at, std::unique_ptr<XmlNode> node);

    private:
        std::string declaration; // <?xml ... ?>, when the file had one
        std::vector<std::unique_ptr<XmlNode>> top; // comments around the outermost element, and it
        bool finalNewline = true;
        bool crlf = false; // the file's lines end in \r\n, as git checks them out on Windows
        std::vector<XmlNode*> byLine; // the elements by the line they start on (write)
    };

    // whether `ancestor` is `node` or holds it
    [[nodiscard]] bool contains(const XmlNode& ancestor, const XmlNode& node);
}

#endif //METEORSHIP_UI_EDITOR_VIEWDOCUMENT_H
