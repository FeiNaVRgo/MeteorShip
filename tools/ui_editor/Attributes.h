#ifndef METEORSHIP_UI_EDITOR_ATTRIBUTES_H
#define METEORSHIP_UI_EDITOR_ATTRIBUTES_H

// Every attribute a view file can give a node (UI_SCREENS.md), as the UI editor's inspector
// lists them: what kind of value each takes, which group it is shown in, and which kinds of
// node it matters for. The properties come from the scene graph's own table (ui::graph::info),
// so a property added there shows up here.

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ui/Graph/Node.h"

namespace ms::ui_editor {
    enum class Group { Identity, Content, Layout, Look, Behaviour, Events };

    enum class Input {
        Text,      // any words (bindings welcome)
        Name,      // letters, digits and _ (fx:id)
        Number,
        Boolean,
        Color,
        Insets,
        Pos,
        Font,
        Look,
        BarStyle,
        Handler,   // #function of the controller
        ViewName,  // another view file (Include's source)
        Sprite,    // a sprite's name, or ${picture}
    };

    struct AttributeInfo {
        std::string name; // as a view file writes it
        Group group = Group::Content;
        Input input = Input::Text;
        std::optional<ui::graph::Prop> prop; // the property it sets, if it is one
        std::string help;
    };

    // every attribute there is, in the order the inspector shows them
    [[nodiscard]] const std::vector<AttributeInfo>& allAttributes();
    [[nodiscard]] const AttributeInfo* attributeInfo(std::string_view name);
    // whether it matters for this kind of node in that kind of parent (nullopt: the outermost)
    [[nodiscard]] bool matters(const AttributeInfo& attribute, ui::graph::Kind kind, std::optional<ui::graph::Kind> parent, bool root);
    [[nodiscard]] std::string_view groupName(Group group);
    // the names an input offers (colours, positions, fonts...); none for free text and numbers
    [[nodiscard]] std::vector<std::string> choicesFor(Input input);

    // ---- kinds ----
    // the kinds as the editor's library offers them: every one, in its group (KindInfo::group)
    struct LibraryGroup {
        const char* title;
        std::vector<ui::graph::Kind> kinds;
    };
    [[nodiscard]] const std::vector<LibraryGroup>& library();

    // a colour as a view file writes it: #rrggbb, or #rrggbbaa when it is see-through
    [[nodiscard]] std::string shortColorText(nk_color color);
    // what a new node of this kind is given, so it reads and shows at once
    [[nodiscard]] std::vector<std::pair<std::string, std::string>> startingAttributes(ui::graph::Kind kind);
    [[nodiscard]] std::string_view kindHelp(ui::graph::Kind kind);

    // a node's value as a view file would write it ("label-bold", "TOP_LEFT", "16 8")
    [[nodiscard]] std::string valueText(const ui::graph::Value& value, ui::graph::ValueType type);
}

#endif //METEORSHIP_UI_EDITOR_ATTRIBUTES_H
