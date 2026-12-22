// The UI editor's view documents (tools/ui_editor/ViewDocument.h): read and written back
// without changing a byte, every node of the preview finding its element, edits keeping the
// file's formatting.

#include "TestFramework.h"
#include "UiLook.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>

#include "engine/Files/DataPath.h"
#include "ui/Graph/ViewFile.h"
#include "ui_editor/Attributes.h"
#include "ui_editor/ViewDocument.h"

using namespace ms;
using namespace ms::ui_editor;
namespace graph = ms::ui::graph;

namespace {
    std::string fileText(const std::filesystem::path& file) {
        std::ifstream in(file, std::ios::binary);
        return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }

    ViewDocument document(const std::string_view text) {
        auto parsed = ViewDocument::parse(text);
        if (!parsed) std::printf("  document error: %s\n", parsed.error().c_str());
        CHECK(parsed.has_value());
        return parsed ? std::move(*parsed) : *ViewDocument::parse("<Pane/>");
    }

    std::vector<std::filesystem::path> shippedViews() {
        std::vector<std::filesystem::path> files;
        for (const auto& entry : std::filesystem::directory_iterator(engine::files::dataPath("assets/screens"))) {
            if (entry.path().extension() == ".xml") files.push_back(entry.path());
        }
        return files;
    }
}

TEST(ui_editor_writes_every_shipped_view_back_unchanged) {
    test::useGameLook();
    const auto files = shippedViews();
    CHECK(files.size() >= 16);
    for (const auto& file : files) {
        const auto text = fileText(file);
        auto read = document(text);
        if (read.write() != text) std::printf("  %s changes when written back\n", file.filename().string().c_str());
        CHECK(read.write() == text);
    }
}

TEST(ui_editor_finds_the_element_of_every_node_by_its_line) {
    test::useGameLook();
    for (const auto& file : shippedViews()) {
        auto read = document(fileText(file));
        const auto preview = read.previewText();
        const auto view = graph::parseView(preview, file.stem().string());
        CHECK(view.has_value());
        if (!view) continue;
        std::function<void(const graph::Node&)> check = [&](const graph::Node& node) {
            const auto* element = read.elementAt(node.line);
            const bool found = element && element->name == graph::kindName(node.kind);
            if (!found) std::printf("  %s line %d: no <%s> there\n", file.filename().string().c_str(), node.line,
                                    std::string(graph::kindName(node.kind)).c_str());
            CHECK(found);
            for (const auto& child : node.children) check(*child);
            for (const auto& child : node.repeatTemplate) check(*child);
        };
        check(*view->root);
    }
}

TEST(ui_editor_keeps_two_elements_on_a_line_apart_for_the_preview) {
    test::useGameLook();
    auto read = document("<HBox>\n  <Region/><Label text=\"a\"/>\n</HBox>\n");
    // saved as it was, but each its own line in the preview's text
    CHECK(read.write() == "<HBox>\n  <Region/><Label text=\"a\"/>\n</HBox>\n");
    (void)read.previewText();
    CHECK(read.elementAt(2) && read.elementAt(2)->name == "Region");
    CHECK(read.elementAt(3) && read.elementAt(3)->name == "Label");
}

TEST(ui_editor_edits_keep_the_files_formatting) {
    test::useGameLook();
    auto read = document("<!-- a comment -->\n<VBox spacing=\"4\"\n      padding=\"8\">\n\n  <Label text=\"A &amp; B\"/>\n  <Label>WAVE</Label>\n</VBox>\n");
    auto* root = read.root();
    CHECK(root && root->elements().size() == 2);
    // a value changed where it is; one added at the end
    root->set("spacing", "6");
    root->set("alignment", "CENTER");
    CHECK(read.write() == "<!-- a comment -->\n<VBox spacing=\"6\"\n      padding=\"8\" alignment=\"CENTER\">\n\n"
                          "  <Label text=\"A &amp; B\"/>\n  <Label>WAVE</Label>\n</VBox>\n");
    CHECK(root->elements()[0]->get("text") == "A & B");
    CHECK(root->elements()[1]->textChild() && root->elements()[1]->textChild()->name == "WAVE");
    // an attribute that makes the line too long goes onto a line of its own, under the first
    auto* label = root->elements()[0];
    label->set("tooltip", std::string(120, 'x'));
    const auto text = read.write();
    CHECK(text.find("<Label text=\"A &amp; B\"\n         tooltip=\"xxx") != std::string::npos);
    // moved: out of the VBox's end, into its start
    auto taken = read.detach(*root->elements()[1]);
    CHECK(taken != nullptr);
    read.insert(*root, 0, std::move(taken));
    CHECK(root->elements()[0]->textChild() != nullptr);
    CHECK(read.write().find("padding=\"8\" alignment=\"CENTER\">\n  <Label>WAVE</Label>\n\n  <Label text=") != std::string::npos);
}

TEST(ui_editor_keeps_the_files_line_endings) {
    test::useGameLook();
    // as git checks a view out on Windows: a comment over two lines, a wrapped attribute, a blank line
    const std::string text = "<!-- a comment,\r\n     and more of it -->\r\n<VBox spacing=\"4\"\r\n      padding=\"8\">\r\n\r\n"
                             "  <Label text=\"A\"/>\r\n</VBox>\r\n";
    auto read = document(text);
    CHECK(read.write() == text); // else every view would open as changed
    // an edit changes what was edited, and what it adds ends its lines the same way
    read.root()->set("spacing", "6");
    read.root()->elements()[0]->set("tooltip", std::string(120, 'x'));
    const auto edited = read.write();
    CHECK(edited.starts_with("<!-- a comment,\r\n     and more of it -->\r\n<VBox spacing=\"6\"\r\n      padding=\"8\">\r\n\r\n"));
    CHECK(edited.find("<Label text=\"A\"\r\n         tooltip=\"xxx") != std::string::npos);
    for (std::size_t i = 0; i < edited.size(); ++i) {
        if (edited[i] == '\n') CHECK(i > 0 && edited[i - 1] == '\r');
    }
    // undo reads the text again, and the preview finds an element by its line as ever
    CHECK(document(edited).write() == edited);
    const auto preview = read.previewText();
    CHECK(preview.find('\r') == std::string::npos);
    CHECK(read.elementAt(read.root()->line) == read.root());
}

TEST(ui_editor_copies_a_node_as_xml_and_back) {
    test::useGameLook();
    auto read = document("<VBox>\n  <HBox spacing=\"2\">\n    <Label text=\"&lt;x&gt;\"/>\n  </HBox>\n</VBox>\n");
    const auto* box = read.root()->elements()[0];
    const auto text = nodeText(*box);
    CHECK(text == "<HBox spacing=\"2\">\n  <Label text=\"&lt;x&gt;\"/>\n</HBox>");
    auto back = nodeFromText(text);
    CHECK(back && back->name == "HBox" && back->elements().size() == 1 && back->elements()[0]->get("text") == "<x>");
    CHECK(nodeFromText("not xml") == nullptr);
}

TEST(ui_editor_refuses_what_it_cant_read) {
    test::useGameLook();
    CHECK(!ViewDocument::parse("").has_value());
    CHECK(!ViewDocument::parse("<A></B>").has_value());
    CHECK(!ViewDocument::parse("<A/><B/>").has_value());
    CHECK(!ViewDocument::parse("<A x=1/>").has_value());
    CHECK(!ViewDocument::parse("<A><!DOCTYPE x></A>").has_value());
}

TEST(ui_editor_lists_attributes_where_they_matter) {
    test::useGameLook();
    using graph::Kind;
    const auto* text = attributeInfo("text");
    const auto* grow = attributeInfo("HBox.hgrow");
    const auto* font = attributeInfo("font");
    CHECK(text && grow && font);
    CHECK(matters(*text, Kind::Label, Kind::VBox, false));
    CHECK(!matters(*text, Kind::VBox, Kind::VBox, false));
    CHECK(matters(*grow, Kind::Label, Kind::HBox, false));
    CHECK(!matters(*grow, Kind::Label, Kind::VBox, false));
    CHECK(font->input == Input::Font && font->prop.has_value());
    CHECK(attributeInfo("onAction") && attributeInfo("onAction")->input == Input::Handler);
    // every property of the scene graph has an attribute (or an alias of one)
    for (std::size_t i = 0; i < graph::PropCount; ++i) {
        const auto& property = graph::info(static_cast<graph::Prop>(i));
        const bool listed = attributeInfo(property.xml) != nullptr || property.prop == graph::Prop::Margin;
        if (!listed) std::printf("  the editor doesn't list %s\n", std::string(property.xml).c_str());
        CHECK(listed);
    }
    // a value as a view file writes it
    CHECK(valueText(graph::Value{graph::Insets{6.f, 8.f, 6.f, 8.f}}, graph::ValueType::Insets) == "6 8");
    CHECK(valueText(*graph::parseValue(graph::ValueType::Pos, "center_left"), graph::ValueType::Pos) == "CENTER_LEFT");
    CHECK(valueText(*graph::parseValue(graph::ValueType::Font, "label-bold"), graph::ValueType::Font) == "label-bold");
    CHECK(valueText(*graph::parseValue(graph::ValueType::Color, "cyan"), graph::ValueType::Color) == "cyan");
    CHECK(valueText(*graph::parseValue(graph::ValueType::Number, "Infinity"), graph::ValueType::Number) == "Infinity");
}

TEST(ui_editor_writes_a_solid_colour_without_its_alpha) {
    CHECK(shortColorText({1, 2, 255, 255}) == "#0102ff");
    CHECK(shortColorText({1, 2, 255, 254}) == "#0102fffe");
}

TEST(ui_editor_offers_every_kind_ready_to_use) {
    test::useGameLook();
    std::size_t offered = 0;
    for (std::size_t i = 0; i < graph::KindCount; ++i) {
        const auto kind = static_cast<graph::Kind>(i);
        const std::string name(graph::kindName(kind));
        // once in the library, under its own group's title
        std::size_t times = 0;
        for (std::size_t group = 0; group < library().size(); ++group) {
            const auto here = static_cast<std::size_t>(std::ranges::count(library()[group].kinds, kind));
            times += here;
            if (here > 0) CHECK(group == static_cast<std::size_t>(graph::info(kind).group));
        }
        if (times != 1) std::printf("  the library has <%s> %zu times\n", name.c_str(), times);
        CHECK(times == 1);
        offered += times;
        CHECK(!kindHelp(kind).empty());
        // and what a new one is given is an attribute that matters for it, in a view that reads
        std::string element = "<" + name;
        for (const auto& [attribute, value] : startingAttributes(kind)) {
            const auto* known = attributeInfo(attribute);
            const bool fits = known && matters(*known, kind, graph::Kind::VBox, false);
            if (!fits) std::printf("  a new <%s> is given %s, which isn't for it\n", name.c_str(), attribute.c_str());
            CHECK(fits);
            element += " " + attribute + "=\"" + value + "\"";
        }
        const auto view = graph::parseView("<VBox>" + element + "/></VBox>", "test");
        if (!view) std::printf("  a new <%s>: %s\n", name.c_str(), view.error().c_str());
        CHECK(view.has_value());
        if (view) CHECK(view->warnings.empty());
    }
    CHECK(offered == graph::KindCount);
}
