#ifndef METEORSHIP_UI_EDITOR_EDITOR_H
#define METEORSHIP_UI_EDITOR_EDITOR_H

// The UI editor (UI_SCREENS.md, The UI editor), after JavaFX's Scene Builder: a view's
// hierarchy and a library of kinds on the left, the view as the game shows it in the middle,
// the selected node's attributes on the right. Every edit shows at once; Save writes the view
// file, which a running game picks up within half a second.

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <SFML/System/Vector2.hpp>

#include "game/UI/Graph/Node.h"
#include "ui_editor/Attributes.h"
#include "ui_editor/Preview.h"
#include "ui_editor/ViewDocument.h"

namespace sf {
    class RenderWindow;
}

namespace ms::ui_editor {
    class Editor {
    public:
        explicit Editor(sf::RenderWindow& window, const std::string& firstView);
        // until the window closes
        void run();

    private:
        struct Snapshot {
            std::string text;
            std::vector<std::size_t> selection;
        };
        enum class Place { Inside, Before, After };

        sf::RenderWindow& window;
        Preview preview;
        std::vector<std::string> views; // assets/screens/*.xml

        // ---- the open view ----
        std::string viewName;
        std::optional<ViewDocument> document;
        std::string savedText; // as on disk (empty for a new view)
        bool onDisk = false;
        std::filesystem::file_time_type writtenAt{};
        bool changedOnDisk = false;
        std::string problem;               // why the text makes no view now (the preview keeps the last that did)
        std::vector<std::string> warnings; // what its view file would log
        std::vector<Snapshot> undoStack;
        std::vector<Snapshot> redoStack;
        std::optional<std::string> editStart; // the text before a field was typed into
        XmlNode* selected = nullptr;
        XmlNode* hovered = nullptr; // under the mouse, in the preview or the tree
        bool reveal = false;        // the tree opens to the selection and scrolls to it
        // edits that change the tree, done once the panels are drawn (not while they walk it)
        std::vector<std::function<void()>> later;

        // ---- the preview panel ----
        bool using_ = false;   // clicks go to the view instead of selecting
        bool showBounds = false;
        int sizeChoice = 0;
        int zoomChoice = 0;
        sf::Vector2u previewSize{1280, 720};
        float imageScale = 1.f;
        float imageX = 0.f, imageY = 0.f;
        bool previewHovered = false;
        bool previewKeys = false; // keys go to the view (it was clicked while in use)
        bool pressedInView = false; // the mouse went down on the view and isn't up yet (a drag)
        XmlNode* hoveredBefore = nullptr; // last frame's (the tree is drawn before the preview); only compared
        std::optional<sf::Vector2f> pointer;

        // ---- the rest ----
        bool showEveryProperty = false;
        bool showInfo = false;
        std::size_t logSeen = 0; // lines of the log before "Clear"
        std::string logLast;
        float sinceFileCheck = 0.f;
        std::string wantedView;  // asked for while the open one has unsaved changes
        bool askingQuit = false;
        bool quitting = false;
        bool askingNewView = false;
        std::string newViewName;
        std::string status;      // the last thing done ("Saved ...")

        void scanViews();
        bool open(const std::string& name);
        bool save();
        void reloadFromDisk();
        [[nodiscard]] bool dirty() const;
        [[nodiscard]] std::filesystem::path fileOf(const std::string& name) const;

        // ---- edits ----
        void updatePreview();
        void checkpoint();       // before an edit, for undo
        void finishTyping();     // a field typed into lost focus
        void restore(const Snapshot& snapshot);
        void undo();
        void redo();
        void select(XmlNode* node);
        XmlNode* insertKind(ui::graph::Kind kind, XmlNode& at, Place place);
        void move(XmlNode& node, XmlNode& at, Place place);
        void remove(XmlNode& node);
        void duplicate(XmlNode& node);
        void shift(XmlNode& node, int by);
        void wrap(XmlNode& node, ui::graph::Kind kind);
        void copy(const XmlNode& node);
        void paste();
        void changeKind(XmlNode& node, ui::graph::Kind kind);

        // ---- panels ----
        void frame(float seconds);
        void menuBar();
        void shortcuts();
        void viewsPanel();
        void treePanel();
        void treeNode(XmlNode& node);
        void treeMenu(XmlNode& node);
        void libraryPanel();
        void previewPanel(float seconds);
        void inspector();
        void attributeRow(XmlNode& node, const AttributeInfo& attribute, const ui::graph::Node* built);
        void modelPanel();
        void logPanel();
        void modals();

        // ---- the preview's nodes and the document's elements ----
        [[nodiscard]] XmlNode* elementOf(const ui::graph::Node& node) const;
        [[nodiscard]] const ui::graph::Node* builtFor(const XmlNode& element) const;
        [[nodiscard]] XmlNode* elementAt(sf::Vector2f point) const;
        [[nodiscard]] bool canHold(const XmlNode& node) const;
    };
}

#endif //METEORSHIP_UI_EDITOR_EDITOR_H
