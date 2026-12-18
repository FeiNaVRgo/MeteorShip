#ifndef METEORSHIP_GRAPH_STAGE_H
#define METEORSHIP_GRAPH_STAGE_H

// The stage the views are shown on (UI_SCREENS.md), after JavaFX's Stage and Scene: it
// reads the view files and the stylesheet (and again when they are saved), makes a view's
// nodes and its Lua controller when a scene shows it, feeds the controller the mouse, and
// every frame runs the pulse: controllers' update, bindings, styles, layout, drawing.
//
// A frame: input (pointer*, wheel, keys) during the window's events, each followed by
// dispatch(), which runs the controllers' handlers it asked for (never while anything
// draws), so the game knows whether a key was taken; pulse() at the end.

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <SFML/Graphics/Rect.hpp>
#include <SFML/System/Vector2.hpp>
#include <sol/forward.hpp>

#include "ui/Graph/Css.h"
#include "ui/Graph/Node.h"
#include "ui/Graph/Toolkit.h"
#include "ui/Graph/ViewFile.h"

namespace ms::ui::graph {
    class Stage {
    public:
        using ViewId = std::uint32_t;

        // `folder` (relative to the data folder) holds the view files and style.css
        explicit Stage(const Toolkit& toolkit, std::string folder = "assets/screens");
        ~Stage();
        Stage(const Stage&) = delete;
        Stage& operator=(const Stage&) = delete;

        void setLua(sol::state& lua);

        // ---- views ----
        // shows the view (on top of those already shown) and makes its controller; 0 when
        // no Lua state is set yet
        ViewId show(std::string_view name);
        void hide(ViewId id);
        // the table its ${bindings} read and the game may fill; invalid once it is hidden
        [[nodiscard]] sol::table model(ViewId id);
        // its nodes as last laid out (nullptr before its first pulse, or once it is hidden); each
        // node's viewLine is the line in the view's own file it stands for (the UI editor)
        [[nodiscard]] const Node* root(ViewId id) const;

        // ---- input, in window pixels ----
        void pointerMoved(sf::Vector2f position);
        // true when the press is the UI's: on a node that takes the mouse, or closing an open list
        bool pointerPressed(sf::Vector2f position);
        void pointerReleased(sf::Vector2f position);
        void pointerLeft();
        void wheel(sf::Vector2f position, float delta);
        // a letter typed: into the text field being typed into, if one is
        void textEntered(char32_t letter);
        // a key: Backspace, Enter and Escape for the text field being typed into; else for the
        // views' controllers (their key(self, name), the view on top first)
        void keyPressed(std::string_view name);
        // a text field is being typed into: the keyboard is the UI's, not the game's
        [[nodiscard]] bool typing() const { return focused.get() != nullptr; }
        // something is being dragged (drag and drop, UI_SCREENS.md): the mouse is the UI's
        [[nodiscard]] bool dragging() const;
        // where the node with that fx:id in that view was laid out (window pixels), if it is shown
        [[nodiscard]] std::optional<sf::FloatRect> bounds(ViewId view, std::string_view id) const;
        // Runs the handlers the input asked for; true when a controller's key(self, name)
        // took a key (returned true), which then isn't the game's.
        bool dispatch();
        // a node that takes the mouse is under it, something is dragged, or a ComboBox's open
        // list is there: a press there is the UI's (the game doesn't fire through it)
        [[nodiscard]] bool captures(sf::Vector2f position) const;

        // ---- files ----
        // every half second of `seconds`: files saved since are read again
        void poll(float seconds);
        // F5: all of them again, and every view is made anew
        void reloadAll();
        // goes up whenever a file is read again
        [[nodiscard]] std::uint64_t version() const { return changes; }
        // the UI editor: a view file's text from `xml` instead of its file (not saved yet) until
        // useFile; views made from it are made anew. False when the text doesn't make a view (the
        // last version that worked stays). Its problems aren't logged: the editor shows them.
        bool useText(std::string_view name, std::string xml);
        void useFile(std::string_view name);

        // the frame: updates, bindings, styles, layout, then drawing onto `canvas`
        void pulse(float seconds, sf::Vector2f size, nk_command_buffer* canvas);

    private:
        struct View;
        struct Pending;
        struct Drag;
        struct Entry {
            std::filesystem::path file;
            std::filesystem::file_time_type written{};
            std::shared_ptr<const ViewFile> view; // the last version that worked
            std::uint64_t version = 0;
            std::optional<std::string> text; // useText's, read instead of the file
        };

        const Toolkit& toolkit;
        std::string folder;
        sol::state* lua = nullptr;
        std::map<std::string, Entry, std::less<>> entries;
        Entry styleEntry;
        Stylesheet sheet;
        std::uint64_t sheetVersion = 0;
        std::uint64_t changes = 0;
        float sinceCheck = 0.f;
        std::vector<std::unique_ptr<View>> views;
        ViewId nextId = 1;
        std::vector<Pending> pending;
        std::vector<std::string> keys; // pressed for the controllers since the last dispatch

        // the mouse
        std::optional<sf::Vector2f> pointer;
        NodeRef hovered;
        NodeRef pressed;
        NodeRef sliding;   // a Slider being dragged
        NodeRef combo;     // a ComboBox whose list is open
        int comboHovered = -1;
        NodeRef focused;   // the TextField being typed into
        std::unique_ptr<Drag> drag; // pressed on a node with onDragDetected, until let go
        bool dropAccepted = false;  // the last onDragDropped took what was dropped
        // the node under the mouse and its parents, innermost first: all of them are hovered,
        // as in JavaFX (a row's onMouseEntered fires over its icon too)
        std::vector<NodeRef> hoverChain;
        float hoverTime = 0.f; // how long the mouse has rested on `hovered` (its tooltip)
        float time = 0.f;

        // the file's entry, read the first time it is asked for (from `text` instead of its file, if given)
        Entry* entry(std::string_view name, std::optional<std::string> text = std::nullopt);
        bool read(const std::string& name, Entry& entry);
        void readStyle();
        void build(View& view);
        [[nodiscard]] bool outdated(const View& view);
        // <Include>s under `node` replaced by the views they name (and noted in view's sources)
        void expand(Node& node, View& view, int depth);
        void drawCanvas(View& view, Node& node, nk_command_buffer* canvas);
        void focus(Node* node);
        // the drag goes over what is under the mouse now: entered / exited / over to the drop targets
        void dragTo(sf::Vector2f position);
        void startDrag(const sol::protected_function_result& result);
        void bind(View& view);
        void update(View& view, float seconds);
        [[nodiscard]] bool redefined(const View& view) const;
        [[nodiscard]] Node* pick(sf::Vector2f position) const;
        void hover(Node* node);
        void queue(Node& node, Event event, std::optional<double> number = std::nullopt, std::optional<bool> truth = std::nullopt,
                   std::optional<std::string> text = std::nullopt);
        // a mouse event bubbles, as in JavaFX: it goes to the nearest of the node and its
        // parents that has a handler for it
        void queueBubbling(Node& node, Event event);
        // the item of the Repeat `node` was made for, pushed onto the Lua stack; false (nothing
        // pushed) when it wasn't made for one
        bool pushItem(View& view, const Node& node);
        View* viewOf(Node& node);
        void collect();
    };
}

#endif //METEORSHIP_GRAPH_STAGE_H
