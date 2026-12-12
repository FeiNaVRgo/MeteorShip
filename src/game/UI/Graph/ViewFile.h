#ifndef METEORSHIP_GRAPH_VIEWFILE_H
#define METEORSHIP_GRAPH_VIEWFILE_H

// A view file, assets/screens/<name>.xml, as FXML writes one (UI_SCREENS.md):
//
//   <StackPane fx:controller="settings">
//     <VBox styleClass="panel" prefWidth="600">
//       <Label text="SETTINGS" styleClass="title"/>
//       <Slider fx:id="volume" value="${volume}" onAction="#volume"/>
//     </VBox>
//   </StackPane>
//
// Elements are kinds of node, attributes their properties; "${path}" binds one to the
// view's model, "#name" names the controller's function an event calls.

#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "game/UI/Graph/Node.h"

namespace ms::ui::graph {
    struct ViewFile {
        std::string name;
        std::string controller;            // fx:controller, else the view's name
        std::unique_ptr<Node> root;        // copied for every time the view is shown
        std::vector<std::string> warnings; // what was ignored ("line 4: <Label> has no 'colour'")
    };

    // The view in `xml`. What can't be built (not XML, an unknown element, a value that can't
    // be read) gives the first problem with its line; what can be ignored is in warnings.
    [[nodiscard]] std::expected<ViewFile, std::string> parseView(std::string_view xml, std::string_view name);
    // "${volume}%" read into its parts; the error when a ${ is never closed or names nothing
    [[nodiscard]] std::expected<Template, std::string> parseTemplate(std::string_view text);
    // "left.label" or "!busy" (no ${}); nullopt when it isn't one
    [[nodiscard]] std::optional<Path> parsePath(std::string_view text);
}

#endif //METEORSHIP_GRAPH_VIEWFILE_H
