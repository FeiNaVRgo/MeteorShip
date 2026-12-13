#include "ui_editor/Editor.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <iterator>
#include <set>
#include <system_error>

#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Window/Event.hpp>
#include <imgui.h>
#include <imgui_stdlib.h>
#include <sol/sol.hpp>

#include "engine/Utility/DataPath.h"
#include "engine/Utility/Log.h"
#include "engine/Utility/Reflection.h"
#include "game/UI/Graph/ViewFile.h"
#include "ui_editor/ImGuiSfml.h"

namespace ms::ui_editor {
    namespace {
        using ui::graph::Kind;
        using ui::graph::Node;

        constexpr const char* ViewFolder = "assets/screens";
        constexpr std::size_t MostUndo = 300;

        struct SizeChoice {
            const char* name;
            unsigned width, height;
        };
        constexpr SizeChoice Sizes[] = {
            {"1280 x 720", 1280, 720}, {"1600 x 900", 1600, 900}, {"1920 x 1080", 1920, 1080},
            {"2560 x 1440", 2560, 1440}, {"1024 x 768", 1024, 768}, {"The panel's size", 0, 0},
        };
        constexpr int PanelSize = 5;
        constexpr const char* Zooms[] = {"Fit", "50%", "100%", "200%", "300%"};

        // the editor's own colours
        const ImVec4 Accent(0.40f, 0.86f, 0.92f, 1.f);
        const ImVec4 Dim(0.55f, 0.58f, 0.62f, 1.f);
        const ImVec4 Bad(1.f, 0.42f, 0.42f, 1.f);
        const ImVec4 Warning(1.f, 0.78f, 0.35f, 1.f);
        constexpr ImU32 HoverLine = IM_COL32(110, 220, 235, 255);
        constexpr ImU32 SelectLine = IM_COL32(255, 170, 60, 255);
        constexpr ImU32 BoundsLine = IM_COL32(255, 255, 255, 48);

        std::optional<std::string> slurp(const std::filesystem::path& file) {
            std::ifstream in(file, std::ios::binary);
            if (!in) return std::nullopt;
            return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        }

        bool spit(const std::filesystem::path& file, const std::string& text) {
            std::ofstream out(file, std::ios::binary | std::ios::trunc);
            if (!out) return false;
            out << text;
            return static_cast<bool>(out);
        }

        std::filesystem::file_time_type writtenTime(const std::filesystem::path& file) {
            std::error_code error;
            const auto time = std::filesystem::last_write_time(file, error);
            return error ? std::filesystem::file_time_type{} : time;
        }

        bool validName(const std::string_view name) {
            return !name.empty() && std::ranges::all_of(name, [](const char c) {
                return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
            });
        }

        std::optional<Kind> kindOf(const XmlNode& node) { return ui::graph::kindByName(node.name); }

        // "VBox #panel .panel  SETTINGS"
        std::string describe(const XmlNode& node) {
            std::string label = node.name;
            if (const auto id = node.get("fx:id"); !id.empty()) label += " #" + id;
            if (const auto classes = node.get("styleClass"); !classes.empty()) {
                std::string_view rest = classes;
                while (!rest.empty()) {
                    const auto start = rest.find_first_not_of(" \t,");
                    if (start == std::string_view::npos) break;
                    rest = rest.substr(start);
                    const auto end = rest.find_first_of(" \t,");
                    label += " .";
                    label += rest.substr(0, end);
                    if (end == std::string_view::npos) break;
                    rest = rest.substr(end);
                }
            }
            std::string words = node.get("text");
            if (const auto* text = node.textChild()) words = text->name;
            if (node.name == "Include") words = node.get("source");
            if (node.name == "Repeat") words = node.get("items");
            if (!words.empty()) {
                if (words.size() > 28) words = words.substr(0, 26) + "..";
                label += "   \"" + words + "\"";
            }
            return label;
        }

        ImU32 colorOf(const std::string& text) {
            const auto color = ui::graph::parseColor(text);
            if (!color) return 0;
            return IM_COL32(color->r, color->g, color->b, color->a);
        }

        void eachNode(const Node& node, const std::function<void(const Node&)>& visit) {
            visit(node);
            for (const auto& child : node.children) eachNode(*child, visit);
        }

        // where a node was laid out; a Repeat's is around its copies
        std::optional<ImVec4> boxOf(const Node& node) {
            if (!node.shown()) return std::nullopt;
            if (node.kind != Kind::Repeat) return ImVec4(node.x, node.y, node.x + node.width, node.y + node.height);
            std::optional<ImVec4> around;
            for (const auto& child : node.children) {
                const auto box = boxOf(*child);
                if (!box) continue;
                if (!around) around = box;
                else around = ImVec4(std::min(around->x, box->x), std::min(around->y, box->y), std::max(around->z, box->z), std::max(around->w, box->w));
            }
            return around;
        }

        std::string keyText(const sol::object& key) {
            switch (key.get_type()) {
                case sol::type::number: return std::format("[{}]", key.as<double>());
                case sol::type::string: return key.as<std::string>();
                case sol::type::boolean: return key.as<bool>() ? "[true]" : "[false]";
                default: return "[?]";
            }
        }

        std::string handlerName(const std::string& value) {
            const auto start = value.find_first_not_of(" #");
            return start == std::string::npos ? std::string{} : value.substr(start);
        }
    }

    Editor::Editor(sf::RenderWindow& target, const std::string& firstView) : window(target), preview(target) {
        scanViews();
        auto& style = ImGui::GetStyle();
        ImGui::StyleColorsDark(&style);
        style.WindowRounding = 0.f;
        style.FrameRounding = 2.f;
        style.ScrollbarRounding = 2.f;
        style.TabRounding = 2.f;
        style.Colors[ImGuiCol_Header] = ImVec4(0.18f, 0.40f, 0.45f, 0.70f);
        style.Colors[ImGuiCol_HeaderHovered] = ImVec4(0.22f, 0.50f, 0.56f, 0.80f);
        style.Colors[ImGuiCol_HeaderActive] = ImVec4(0.26f, 0.60f, 0.66f, 1.f);
        style.Colors[ImGuiCol_Button] = ImVec4(0.16f, 0.30f, 0.34f, 1.f);
        style.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.22f, 0.44f, 0.50f, 1.f);
        style.Colors[ImGuiCol_CheckMark] = Accent;
        style.Colors[ImGuiCol_TabSelected] = ImVec4(0.20f, 0.42f, 0.47f, 1.f);
        style.Colors[ImGuiCol_TabHovered] = ImVec4(0.24f, 0.52f, 0.58f, 1.f);
        if (!firstView.empty() && std::ranges::contains(views, firstView)) open(firstView);
        else if (!views.empty()) open(std::ranges::contains(views, std::string("main_menu")) ? "main_menu" : views.front());
    }

    // ---- files ----

    std::filesystem::path Editor::fileOf(const std::string& name) const {
        return engine::utility::dataPath(ViewFolder) / (name + ".xml");
    }

    void Editor::scanViews() {
        views.clear();
        std::error_code error;
        for (const auto& entry : std::filesystem::directory_iterator(engine::utility::dataPath(ViewFolder), error)) {
            if (entry.is_regular_file() && entry.path().extension() == ".xml") views.push_back(entry.path().stem().string());
        }
        if (!viewName.empty() && !onDisk && !std::ranges::contains(views, viewName)) views.push_back(viewName);
        std::ranges::sort(views);
    }

    bool Editor::open(const std::string& name) {
        const auto file = fileOf(name);
        const auto text = slurp(file);
        if (!text) {
            status = std::format("Can't read {}", file.string());
            return false;
        }
        auto parsed = ViewDocument::parse(*text);
        if (!parsed) {
            status = std::format("Can't open {}: {}", name, parsed.error());
            return false;
        }
        viewName = name;
        document = std::move(*parsed);
        savedText = *text;
        onDisk = true;
        writtenAt = writtenTime(file);
        changedOnDisk = false;
        undoStack.clear();
        redoStack.clear();
        editStart.reset();
        selected = document->root();
        reveal = true;
        preview.show(name, document->previewText());
        updatePreview();
        status = std::format("Opened {}/{}.xml", ViewFolder, name);
        return true;
    }

    bool Editor::save() {
        if (!document) return false;
        finishTyping();
        const auto text = document->write();
        const auto file = fileOf(viewName);
        if (!spit(file, text)) {
            status = std::format("Couldn't write {}", file.string());
            return false;
        }
        savedText = text;
        onDisk = true;
        writtenAt = writtenTime(file);
        changedOnDisk = false;
        scanViews();
        status = problem.empty() ? std::format("Saved {}/{}.xml", ViewFolder, viewName)
                                 : std::format("Saved {}/{}.xml, but it makes no view yet: {}", ViewFolder, viewName, problem);
        return true;
    }

    void Editor::reloadFromDisk() {
        const auto keep = document ? document->pathOf(selected) : std::vector<std::size_t>{};
        const auto name = viewName;
        if (!open(name)) return;
        if (auto* node = document->atPath(keep); node && node->isElement()) selected = node;
        status = std::format("{}.xml changed on disk: read again", name);
    }

    bool Editor::dirty() const { return document && (!onDisk || document->write() != savedText); }

    // ---- edits ----

    void Editor::updatePreview() {
        if (!document) return;
        auto text = document->previewText();
        auto parsed = ui::graph::parseView(text, viewName);
        if (!parsed) {
            problem = parsed.error();
            return;
        }
        problem.clear();
        warnings = parsed->warnings;
        preview.setText(std::move(text));
    }

    void Editor::checkpoint() {
        if (!document) return;
        finishTyping();
        undoStack.push_back({document->write(), document->pathOf(selected)});
        if (undoStack.size() > MostUndo) undoStack.erase(undoStack.begin());
        redoStack.clear();
    }

    void Editor::finishTyping() {
        if (!editStart || !document) return;
        if (*editStart != document->write()) {
            undoStack.push_back({*editStart, document->pathOf(selected)});
            if (undoStack.size() > MostUndo) undoStack.erase(undoStack.begin());
            redoStack.clear();
        }
        editStart.reset();
    }

    void Editor::restore(const Snapshot& snapshot) {
        auto parsed = ViewDocument::parse(snapshot.text);
        if (!parsed) return;
        document = std::move(*parsed);
        selected = document->atPath(snapshot.selection);
        if (selected && !selected->isElement()) selected = nullptr;
        if (!selected) selected = document->root();
        reveal = true;
        updatePreview();
    }

    void Editor::undo() {
        finishTyping();
        if (undoStack.empty() || !document) return;
        redoStack.push_back({document->write(), document->pathOf(selected)});
        restore(undoStack.back());
        undoStack.pop_back();
        status = "Undone";
    }

    void Editor::redo() {
        if (redoStack.empty() || !document) return;
        undoStack.push_back({document->write(), document->pathOf(selected)});
        restore(redoStack.back());
        redoStack.pop_back();
        status = "Redone";
    }

    void Editor::select(XmlNode* node) {
        if (node && !node->isElement()) node = nullptr;
        if (node != selected) finishTyping();
        selected = node;
    }

    bool Editor::canHold(const XmlNode& node) const {
        if (node.name == "children") return true;
        const auto kind = kindOf(node);
        return kind && holdsChildren(*kind);
    }

    void Editor::move(XmlNode& node, XmlNode& at, const Place place) {
        if (!document || &node == &at || !node.parent) return;
        if (contains(node, at)) {
            status = "A node can't go inside itself";
            return;
        }
        if (place == Place::Inside && !canHold(at)) {
            status = std::format("A {} holds no other nodes", at.name);
            return;
        }
        if (place != Place::Inside && !at.parent) {
            status = "Only one node can be the outermost";
            return;
        }
        if (place != Place::Inside && !canHold(*at.parent)) return;
        checkpoint();
        auto taken = document->detach(node);
        if (!taken) return;
        XmlNode& parent = place == Place::Inside ? at : *at.parent;
        const auto index = place == Place::Inside ? at.children.size() : at.index() + (place == Place::After ? 1 : 0);
        selected = &document->insert(parent, index, std::move(taken));
        reveal = true;
        updatePreview();
    }

    XmlNode* Editor::insertKind(const Kind kind, XmlNode& at, Place place) {
        if (!document) return nullptr;
        if (place == Place::Inside && !canHold(at)) place = Place::After;
        if (place != Place::Inside && (!at.parent || !canHold(*at.parent))) {
            if (!canHold(at)) {
                status = std::format("A {} can't go there", ui::graph::kindName(kind));
                return nullptr;
            }
            place = Place::Inside;
        }
        checkpoint();
        auto element = makeElement(std::string(ui::graph::kindName(kind)));
        for (const auto& [key, value] : startingAttributes(kind)) element->set(key, value);
        XmlNode& parent = place == Place::Inside ? at : *at.parent;
        const auto index = place == Place::Inside ? at.children.size() : at.index() + (place == Place::After ? 1 : 0);
        selected = &document->insert(parent, index, std::move(element));
        reveal = true;
        updatePreview();
        status = std::format("Added a {}", ui::graph::kindName(kind));
        return selected;
    }

    void Editor::remove(XmlNode& node) {
        if (!document || !node.parent) {
            status = "The outermost node stays (change its kind instead)";
            return;
        }
        checkpoint();
        // the selection goes to its neighbour, else its parent
        XmlNode* next = node.parent;
        const auto siblings = node.parent->elements();
        const auto at = std::ranges::find(siblings, &node);
        if (at != siblings.end() && at + 1 != siblings.end()) next = *(at + 1);
        else if (at != siblings.begin() && at != siblings.end()) next = *(at - 1);
        const auto name = node.name;
        (void)document->detach(node);
        selected = next;
        updatePreview();
        status = std::format("Deleted a {}", name);
    }

    void Editor::duplicate(XmlNode& node) {
        if (!document || !node.parent) return;
        checkpoint();
        auto copy = copyNode(node);
        selected = &document->insert(*node.parent, node.index() + 1, std::move(copy));
        reveal = true;
        updatePreview();
    }

    void Editor::shift(XmlNode& node, const int by) {
        if (!document || !node.parent) return;
        const auto siblings = node.parent->elements();
        const auto at = std::ranges::find(siblings, &node);
        if (at == siblings.end()) return;
        const auto index = at - siblings.begin() + by;
        if (index < 0 || index >= static_cast<std::ptrdiff_t>(siblings.size())) return;
        move(node, *siblings[static_cast<std::size_t>(index)], by < 0 ? Place::Before : Place::After);
    }

    void Editor::wrap(XmlNode& node, const Kind kind) {
        if (!document || !node.parent) {
            status = "The outermost node can't be wrapped";
            return;
        }
        checkpoint();
        XmlNode& parent = *node.parent;
        const auto index = node.index();
        auto taken = document->detach(node);
        XmlNode& box = document->insert(parent, index, makeElement(std::string(ui::graph::kindName(kind))));
        // what the old one was held by now holds the box
        for (const char* constraint : {"HBox.hgrow", "VBox.vgrow", "VBox.margin", "HBox.margin", "StackPane.alignment", "StackPane.margin",
                                       "AnchorPane.topAnchor", "AnchorPane.leftAnchor", "AnchorPane.rightAnchor", "AnchorPane.bottomAnchor",
                                       "layoutX", "layoutY"}) {
            if (const auto* found = taken->attribute(constraint)) {
                box.set(constraint, found->value);
                taken->erase(constraint);
            }
        }
        selected = &document->insert(box, 0, std::move(taken));
        selected = &box;
        reveal = true;
        updatePreview();
        status = std::format("Wrapped in a {}", ui::graph::kindName(kind));
    }

    void Editor::copy(const XmlNode& node) {
        ImGui::SetClipboardText(nodeText(node).c_str());
        status = std::format("Copied the {}", node.name);
    }

    void Editor::paste() {
        if (!document) return;
        const char* clipboard = ImGui::GetClipboardText();
        auto node = clipboard ? nodeFromText(clipboard) : nullptr;
        if (!node) {
            status = "Nothing to paste: the clipboard holds no element";
            return;
        }
        XmlNode& at = selected ? *selected : *document->root();
        const Place place = canHold(at) ? Place::Inside : Place::After;
        if (place == Place::After && !at.parent) return;
        checkpoint();
        XmlNode& parent = place == Place::Inside ? at : *at.parent;
        const auto index = place == Place::Inside ? at.children.size() : at.index() + 1;
        selected = &document->insert(parent, index, std::move(node));
        reveal = true;
        updatePreview();
        status = "Pasted";
    }

    void Editor::changeKind(XmlNode& node, const Kind kind) {
        if (!holdsChildren(kind) && !node.elements().empty()) {
            status = std::format("A {} can't hold the nodes in this one", ui::graph::kindName(kind));
            return;
        }
        checkpoint();
        node.name = ui::graph::kindName(kind);
        updatePreview();
    }

    // ---- the preview's nodes and the document's elements ----

    XmlNode* Editor::elementOf(const Node& node) const {
        if (!document || !problem.empty()) return nullptr;
        for (const Node* at = &node; at; at = at->parent) {
            if (auto* element = document->elementAt(at->viewLine)) return element;
        }
        return nullptr;
    }

    const Node* Editor::builtFor(const XmlNode& element) const {
        const Node* root = preview.root();
        if (!root) return nullptr;
        const Node* found = nullptr;
        eachNode(*root, [&](const Node& node) {
            if (found || elementOf(node) != &element) return;
            if (!node.parent || elementOf(*node.parent) != &element) found = &node;
        });
        return found;
    }

    XmlNode* Editor::elementAt(const sf::Vector2f point) const {
        const Node* root = preview.root();
        if (!root) return nullptr;
        const Node* hit = nullptr;
        std::function<void(const Node&)> visit = [&](const Node& node) {
            if (!node.shown()) return;
            if (node.kind != Kind::Repeat && point.x >= node.x && point.y >= node.y && point.x < node.x + node.width &&
                point.y < node.y + node.height) {
                hit = &node;
            }
            // what is drawn later is on top
            for (const auto& child : node.children) visit(*child);
        };
        visit(*root);
        return hit ? elementOf(*hit) : nullptr;
    }

    // ---- the frame ----

    void Editor::run() {
        sf::Clock clock;
        while (window.isOpen() && !quitting) {
            const float seconds = clock.restart().asSeconds();
            while (const auto event = window.pollEvent()) {
                imgui_sfml::handle(*event);
                if (event->is<sf::Event::Closed>()) {
                    if (dirty()) askingQuit = true;
                    else quitting = true;
                }
                // keys go to the view once it was clicked while in use
                if (using_ && previewKeys) {
                    if (const auto* key = event->getIf<sf::Event::KeyPressed>()) {
                        preview.keyPressed(engine::utility::enumIdentifier(key->code));
                    } else if (const auto* typed = event->getIf<sf::Event::TextEntered>()) {
                        preview.textEntered(typed->unicode);
                    }
                }
            }
            imgui_sfml::newFrame(window, seconds);
            frame(seconds);
            preview.pollScripts(seconds);
            preview.frame(seconds, previewSize);
            (void)window.setActive(true);
            window.clear(sf::Color(18, 20, 24));
            imgui_sfml::render();
            window.display();
        }
    }

    void Editor::frame(const float seconds) {
        hovered = nullptr;
        // the file saved by something else
        sinceFileCheck += seconds;
        if (sinceFileCheck >= 1.f && document && onDisk) {
            sinceFileCheck = 0.f;
            if (const auto now = writtenTime(fileOf(viewName)); now != writtenAt) {
                writtenAt = now;
                if (const auto text = slurp(fileOf(viewName)); text && *text != savedText) {
                    if (dirty()) changedOnDisk = true;
                    else reloadFromDisk();
                }
            }
        }

        const auto& io = ImGui::GetIO();
        ImGui::SetNextWindowPos(ImVec2(0.f, 0.f));
        ImGui::SetNextWindowSize(io.DisplaySize);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.f, 4.f));
        ImGui::Begin("##editor", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
                         ImGuiWindowFlags_MenuBar | ImGuiWindowFlags_NoBringToFrontOnFocus);
        ImGui::PopStyleVar();
        menuBar();
        if (ImGui::BeginTable("##columns", 3, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV,
                              ImVec2(0.f, ImGui::GetContentRegionAvail().y))) {
            ImGui::TableSetupColumn("left", ImGuiTableColumnFlags_WidthFixed, 310.f);
            ImGui::TableSetupColumn("middle", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("right", ImGuiTableColumnFlags_WidthFixed, 420.f);
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            viewsPanel();
            treePanel();
            libraryPanel();
            ImGui::TableSetColumnIndex(1);
            previewPanel(seconds);
            ImGui::TableSetColumnIndex(2);
            if (ImGui::BeginTabBar("##right")) {
                if (ImGui::BeginTabItem("Inspector")) {
                    inspector();
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Model")) {
                    modelPanel();
                    ImGui::EndTabItem();
                }
                if (ImGui::BeginTabItem("Log")) {
                    logPanel();
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
            ImGui::EndTable();
        }
        ImGui::End();
        modals();
        shortcuts();
        hoveredBefore = hovered;
        // the edits asked for while the panels were drawn
        auto edits = std::move(later);
        later.clear();
        for (auto& edit : edits) edit();
    }

    void Editor::menuBar() {
        if (!ImGui::BeginMenuBar()) return;
        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("New view...", "Ctrl+N")) askingNewView = true;
            if (ImGui::MenuItem("Save", "Ctrl+S", false, document.has_value())) save();
            if (ImGui::MenuItem("Read again from disk", nullptr, false, onDisk)) later.emplace_back([this] { reloadFromDisk(); });
            ImGui::Separator();
            if (ImGui::MenuItem("Quit")) {
                if (dirty()) askingQuit = true;
                else quitting = true;
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Edit")) {
            if (ImGui::MenuItem("Undo", "Ctrl+Z", false, !undoStack.empty())) later.emplace_back([this] { undo(); });
            if (ImGui::MenuItem("Redo", "Ctrl+Y", false, !redoStack.empty())) later.emplace_back([this] { redo(); });
            ImGui::Separator();
            const bool some = selected != nullptr;
            if (ImGui::MenuItem("Copy", "Ctrl+C", false, some)) copy(*selected);
            if (ImGui::MenuItem("Paste", "Ctrl+V")) later.emplace_back([this] { paste(); });
            if (ImGui::MenuItem("Duplicate", "Ctrl+D", false, some)) later.emplace_back([this, node = selected] { duplicate(*node); });
            if (ImGui::MenuItem("Delete", "Delete", false, some)) later.emplace_back([this, node = selected] { remove(*node); });
            if (ImGui::MenuItem("Move up", "Alt+Up", false, some)) later.emplace_back([this, node = selected] { shift(*node, -1); });
            if (ImGui::MenuItem("Move down", "Alt+Down", false, some)) later.emplace_back([this, node = selected] { shift(*node, 1); });
            if (ImGui::MenuItem("Select the parent", "Escape", false, some && selected->parent)) select(selected->parent);
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Preview")) {
            if (ImGui::MenuItem("Select nodes", "S", !using_)) using_ = false;
            if (ImGui::MenuItem("Use the view", "U", using_)) using_ = true;
            ImGui::MenuItem("Show every node's box", "B", &showBounds);
            ImGui::Separator();
            if (ImGui::MenuItem("Make the view again")) later.emplace_back([this] { preview.restart(); });
            if (ImGui::MenuItem("Read the Lua again", "F5")) later.emplace_back([this] { preview.reloadScripts(); });
            ImGui::EndMenu();
        }
        ImGui::TextDisabled("|");
        if (document) {
            ImGui::TextColored(dirty() ? Warning : Dim, "%s/%s.xml%s", ViewFolder, viewName.c_str(), dirty() ? "  (not saved)" : "");
        }
        if (!status.empty()) {
            ImGui::TextDisabled("|");
            ImGui::TextDisabled("%s", status.c_str());
        }
        ImGui::EndMenuBar();
    }

    void Editor::shortcuts() {
        const auto& io = ImGui::GetIO();
        const bool popup = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false)) save();
        if (popup || io.WantTextInput || (using_ && previewKeys)) return;
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_N, false)) askingNewView = true;
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z, false)) {
            if (io.KeyShift) later.emplace_back([this] { redo(); });
            else later.emplace_back([this] { undo(); });
        }
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Y, false)) later.emplace_back([this] { redo(); });
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_V, false)) later.emplace_back([this] { paste(); });
        if (ImGui::IsKeyPressed(ImGuiKey_F5, false)) later.emplace_back([this] { preview.reloadScripts(); });
        if (!io.KeyCtrl && !io.KeyAlt) {
            if (ImGui::IsKeyPressed(ImGuiKey_S, false)) using_ = false;
            if (ImGui::IsKeyPressed(ImGuiKey_U, false)) using_ = true;
            if (ImGui::IsKeyPressed(ImGuiKey_B, false)) showBounds = !showBounds;
        }
        if (!selected) return;
        XmlNode* node = selected;
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_C, false)) copy(*node);
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_D, false)) later.emplace_back([this, node] { duplicate(*node); });
        if (ImGui::IsKeyPressed(ImGuiKey_Delete, false)) later.emplace_back([this, node] { remove(*node); });
        if (io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_UpArrow)) later.emplace_back([this, node] { shift(*node, -1); });
        if (io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_DownArrow)) later.emplace_back([this, node] { shift(*node, 1); });
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && node->parent) {
            select(node->parent);
            reveal = true;
        }
    }

    // ---- left: the views, the tree, the library ----

    void Editor::viewsPanel() {
        ImGui::SetNextItemWidth(-90.f);
        const std::string shown = viewName.empty() ? std::string("(none)") : viewName + (dirty() ? " *" : "");
        if (ImGui::BeginCombo("##view", shown.c_str(), ImGuiComboFlags_HeightLarge)) {
            for (const auto& name : views) {
                if (ImGui::Selectable(name.c_str(), name == viewName) && name != viewName) {
                    if (dirty()) wantedView = name;
                    else later.emplace_back([this, name] { open(name); });
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::Button("New...", ImVec2(-1.f, 0.f))) askingNewView = true;
    }

    void Editor::treePanel() {
        const float libraryHeight = 250.f;
        ImGui::BeginChild("##tree", ImVec2(0.f, std::max(120.f, ImGui::GetContentRegionAvail().y - libraryHeight)), ImGuiChildFlags_Borders);
        if (document) {
            if (auto* root = document->root()) treeNode(*root);
        }
        reveal = false;
        ImGui::EndChild();
    }

    void Editor::treeNode(XmlNode& node) {
        if (!node.isElement()) return;
        const auto inner = node.elements();
        ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_OpenOnDoubleClick | ImGuiTreeNodeFlags_SpanAvailWidth |
                                   ImGuiTreeNodeFlags_DefaultOpen;
        if (inner.empty()) flags |= ImGuiTreeNodeFlags_Leaf;
        if (&node == selected) flags |= ImGuiTreeNodeFlags_Selected;
        if (reveal && selected && &node != selected && contains(node, *selected)) ImGui::SetNextItemOpen(true);
        const bool known = node.name == "children" || kindOf(node).has_value();
        const bool lit = &node == hoveredBefore;
        if (!known) ImGui::PushStyleColor(ImGuiCol_Text, Bad);
        else if (lit) ImGui::PushStyleColor(ImGuiCol_Text, Accent);
        const bool open = ImGui::TreeNodeEx(&node, flags, "%s", describe(node).c_str());
        if (!known || lit) ImGui::PopStyleColor();
        if (reveal && &node == selected) ImGui::SetScrollHereY(0.4f);
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen()) select(&node);
        if (ImGui::IsItemHovered()) hovered = &node;
        treeMenu(node);

        // drag a node onto another to move it; drop a kind from the library to add one
        if (node.parent && ImGui::BeginDragDropSource()) {
            XmlNode* dragged = &node;
            ImGui::SetDragDropPayload("UI_NODE", &dragged, sizeof(dragged));
            ImGui::TextUnformatted(describe(node).c_str());
            ImGui::EndDragDropSource();
        }
        if (ImGui::BeginDragDropTarget()) {
            const auto top = ImGui::GetItemRectMin();
            const auto bottom = ImGui::GetItemRectMax();
            const float y = ImGui::GetIO().MousePos.y;
            const float h = bottom.y - top.y;
            Place place = Place::Inside;
            if (!canHold(node) || y < top.y + h * 0.25f || y > bottom.y - h * 0.25f) place = y < top.y + h * 0.5f ? Place::Before : Place::After;
            if (!node.parent) place = Place::Inside;
            auto* list = ImGui::GetWindowDrawList();
            if (place == Place::Inside) list->AddRect(top, bottom, SelectLine, 2.f, 0, 2.f);
            else {
                const float lineY = place == Place::Before ? top.y : bottom.y;
                list->AddLine(ImVec2(top.x, lineY), ImVec2(bottom.x, lineY), SelectLine, 2.f);
            }
            constexpr ImGuiDragDropFlags flags = ImGuiDragDropFlags_AcceptNoDrawDefaultRect;
            if (const auto* payload = ImGui::AcceptDragDropPayload("UI_NODE", flags)) {
                XmlNode* dragged = *static_cast<XmlNode* const*>(payload->Data);
                later.emplace_back([this, dragged, target = &node, place] { move(*dragged, *target, place); });
            }
            if (const auto* payload = ImGui::AcceptDragDropPayload("UI_KIND", flags)) {
                const Kind kind = *static_cast<const Kind*>(payload->Data);
                later.emplace_back([this, kind, target = &node, place] { insertKind(kind, *target, place); });
            }
            ImGui::EndDragDropTarget();
        }
        if (open) {
            if (!inner.empty()) {
                for (auto* child : inner) treeNode(*child);
            }
            ImGui::TreePop();
        }
    }

    void Editor::treeMenu(XmlNode& node) {
        if (!ImGui::BeginPopupContextItem()) return;
        select(&node);
        XmlNode* target = &node;
        const auto kinds = [&](const char* label, const Place place) {
            if (!ImGui::BeginMenu(label)) return;
            for (std::size_t i = 0; i < ui::graph::KindCount; ++i) {
                const auto kind = static_cast<Kind>(i);
                if (ImGui::MenuItem(std::string(ui::graph::kindName(kind)).c_str())) {
                    later.emplace_back([this, kind, target, place] { insertKind(kind, *target, place); });
                }
            }
            ImGui::EndMenu();
        };
        if (canHold(node)) kinds("Add inside", Place::Inside);
        if (node.parent) {
            kinds("Add before", Place::Before);
            kinds("Add after", Place::After);
            if (ImGui::BeginMenu("Wrap in")) {
                for (const Kind kind : {Kind::VBox, Kind::HBox, Kind::StackPane, Kind::AnchorPane, Kind::Pane, Kind::TilePane, Kind::ScrollPane}) {
                    if (ImGui::MenuItem(std::string(ui::graph::kindName(kind)).c_str())) {
                        later.emplace_back([this, kind, target] { wrap(*target, kind); });
                    }
                }
                ImGui::EndMenu();
            }
        }
        if (ImGui::BeginMenu("Change kind to")) {
            for (std::size_t i = 0; i < ui::graph::KindCount; ++i) {
                const auto kind = static_cast<Kind>(i);
                if (ImGui::MenuItem(std::string(ui::graph::kindName(kind)).c_str(), nullptr, node.name == ui::graph::kindName(kind))) {
                    later.emplace_back([this, kind, target] { changeKind(*target, kind); });
                }
            }
            ImGui::EndMenu();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Copy", "Ctrl+C")) copy(node);
        if (ImGui::MenuItem("Paste", "Ctrl+V")) later.emplace_back([this] { paste(); });
        if (node.parent) {
            if (ImGui::MenuItem("Duplicate", "Ctrl+D")) later.emplace_back([this, target] { duplicate(*target); });
            if (ImGui::MenuItem("Move up", "Alt+Up")) later.emplace_back([this, target] { shift(*target, -1); });
            if (ImGui::MenuItem("Move down", "Alt+Down")) later.emplace_back([this, target] { shift(*target, 1); });
            ImGui::Separator();
            if (ImGui::MenuItem("Delete", "Delete")) later.emplace_back([this, target] { remove(*target); });
        }
        ImGui::EndPopup();
    }

    void Editor::libraryPanel() {
        ImGui::BeginChild("##library", ImVec2(0.f, 0.f), ImGuiChildFlags_Borders);
        ImGui::TextColored(Dim, "Library: click to add, or drag into the tree");
        const auto group = [&](const char* title, const std::initializer_list<Kind> kinds) {
            ImGui::SeparatorText(title);
            const float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
            bool first = true;
            for (const Kind kind : kinds) {
                const std::string name(ui::graph::kindName(kind));
                const float width = ImGui::CalcTextSize(name.c_str()).x + ImGui::GetStyle().FramePadding.x * 2.f;
                if (!first && ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + width < right) ImGui::SameLine();
                first = false;
                if (ImGui::Button(name.c_str()) && document) {
                    later.emplace_back([this, kind] {
                        XmlNode* at = selected ? selected : document->root();
                        if (at) insertKind(kind, *at, canHold(*at) ? Place::Inside : Place::After);
                    });
                }
                if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", std::string(kindHelp(kind)).c_str());
                if (ImGui::BeginDragDropSource()) {
                    ImGui::SetDragDropPayload("UI_KIND", &kind, sizeof(kind));
                    ImGui::Text("Add a %s", name.c_str());
                    ImGui::EndDragDropSource();
                }
            }
        };
        group("Panes", {Kind::VBox, Kind::HBox, Kind::StackPane, Kind::AnchorPane, Kind::Pane, Kind::TilePane, Kind::ScrollPane, Kind::Region});
        group("Controls", {Kind::Label, Kind::Button, Kind::ToggleButton, Kind::CheckBox, Kind::Slider, Kind::ComboBox, Kind::TextField,
                           Kind::ImageView, Kind::Bar, Kind::KeyCap, Kind::Canvas});
        group("Structure", {Kind::Include, Kind::Repeat});
        ImGui::EndChild();
    }

    // ---- middle: the preview ----

    void Editor::previewPanel(const float seconds) {
        (void)seconds;
        if (ImGui::RadioButton("Select", !using_)) using_ = false;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Clicks pick nodes (S)");
        ImGui::SameLine();
        if (ImGui::RadioButton("Use", using_)) using_ = true;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Clicks, keys and drags go to the view and its controller (U)");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(150.f);
        ImGui::Combo("##size", &sizeChoice, [](void*, const int i) { return Sizes[i].name; }, nullptr, static_cast<int>(std::size(Sizes)));
        ImGui::SameLine();
        ImGui::BeginDisabled(sizeChoice == PanelSize);
        ImGui::SetNextItemWidth(70.f);
        ImGui::Combo("##zoom", &zoomChoice, Zooms, static_cast<int>(std::size(Zooms)));
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::Checkbox("Boxes", &showBounds);
        ImGui::SameLine();
        if (ImGui::Button("Make again")) later.emplace_back([this] { preview.restart(); });
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("The view and its controller made anew (initialize runs again)");
        ImGui::SameLine();
        if (ImGui::Button("Read Lua (F5)")) later.emplace_back([this] { preview.reloadScripts(); });
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Controllers, stand-ins and samples read again (also when they are saved)");

        if (!problem.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, Bad);
            ImGui::TextWrapped("The view can't be made from this: %s (the preview shows the last one that could)", problem.c_str());
            ImGui::PopStyleColor();
        }

        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.05f, 0.05f, 0.06f, 1.f));
        ImGui::BeginChild("##canvas", ImVec2(0.f, -ImGui::GetTextLineHeightWithSpacing()), ImGuiChildFlags_None,
                          ImGuiWindowFlags_HorizontalScrollbar);
        const auto avail = ImGui::GetContentRegionAvail();
        if (sizeChoice == PanelSize) {
            previewSize = {static_cast<unsigned>(std::max(64.f, avail.x)), static_cast<unsigned>(std::max(64.f, avail.y))};
            imageScale = 1.f;
        } else {
            previewSize = {Sizes[sizeChoice].width, Sizes[sizeChoice].height};
            const float fit = std::min(avail.x / static_cast<float>(previewSize.x), avail.y / static_cast<float>(previewSize.y));
            constexpr float ZoomScales[] = {0.f, 0.5f, 1.f, 2.f, 3.f};
            imageScale = zoomChoice == 0 ? (fit >= 1.f ? std::floor(fit) : fit) : ZoomScales[zoomChoice];
        }
        const ImVec2 size(static_cast<float>(previewSize.x) * imageScale, static_cast<float>(previewSize.y) * imageScale);
        // centred when it is smaller than the panel
        auto cursor = ImGui::GetCursorPos();
        if (size.x < avail.x) cursor.x += std::floor((avail.x - size.x) * 0.5f);
        if (size.y < avail.y) cursor.y += std::floor((avail.y - size.y) * 0.5f);
        ImGui::SetCursorPos(cursor);
        const auto origin = ImGui::GetCursorScreenPos();
        imageX = origin.x;
        imageY = origin.y;
        ImGui::InvisibleButton("##view", size, ImGuiButtonFlags_MouseButtonLeft);
        previewHovered = ImGui::IsItemHovered();
        const bool held = ImGui::IsItemActive();
        auto* list = ImGui::GetWindowDrawList();
        if (preview.texture() != 0) {
            list->AddImage(ImTextureRef(static_cast<ImTextureID>(preview.texture())), origin, ImVec2(origin.x + size.x, origin.y + size.y),
                           ImVec2(0.f, 1.f), ImVec2(1.f, 0.f));
        }
        const auto& io = ImGui::GetIO();
        const sf::Vector2f mouse((io.MousePos.x - origin.x) / imageScale, (io.MousePos.y - origin.y) / imageScale);

        (void)held;
        if (using_) {
            // the view gets the mouse as the game would give it, also outside it while a press lasts
            if (previewHovered || pressedInView) {
                if (!pointer || *pointer != mouse) preview.pointerMoved(mouse);
                pointer = mouse;
            }
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                previewKeys = previewHovered;
                if (previewHovered) {
                    preview.pointerPressed(mouse);
                    pressedInView = true;
                }
            }
            if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && pressedInView) {
                preview.pointerReleased(mouse);
                pressedInView = false;
            }
            if (io.MouseWheel != 0.f && previewHovered) preview.wheel(mouse, io.MouseWheel);
            if (!previewHovered && !pressedInView && pointer) {
                preview.pointerLeft();
                pointer.reset();
            }
        } else {
            if (pointer) {
                if (pressedInView) preview.pointerReleased(*pointer);
                preview.pointerLeft();
                pointer.reset();
            }
            pressedInView = false;
            previewKeys = false;
            if (previewHovered) {
                if (auto* under = elementAt(mouse)) {
                    hovered = under;
                    if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
                        select(under);
                        reveal = true;
                    }
                }
            }
        }

        // what the nodes are: boxes over the picture
        const auto toScreen = [&](const ImVec4& box) {
            return std::pair(ImVec2(origin.x + box.x * imageScale, origin.y + box.y * imageScale),
                             ImVec2(origin.x + box.z * imageScale, origin.y + box.w * imageScale));
        };
        if (const Node* root = preview.root()) {
            if (showBounds) {
                eachNode(*root, [&](const Node& node) {
                    if (const auto box = boxOf(node); box && node.kind != Kind::Repeat) {
                        const auto [a, b] = toScreen(*box);
                        list->AddRect(a, b, BoundsLine);
                    }
                });
            }
            const auto outline = [&](const XmlNode* element, const ImU32 color, const float thickness) {
                if (!element) return;
                eachNode(*root, [&](const Node& node) {
                    if (elementOf(node) != element || (node.parent && elementOf(*node.parent) == element)) return;
                    if (const auto box = boxOf(node)) {
                        const auto [a, b] = toScreen(*box);
                        list->AddRect(ImVec2(a.x - 1.f, a.y - 1.f), ImVec2(b.x + 1.f, b.y + 1.f), color, 0.f, 0, thickness);
                    }
                });
            };
            if (hovered != selected) outline(hovered, HoverLine, 1.f);
            outline(selected, SelectLine, 2.f);
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();

        // under it: the size, the mouse, what is under it
        ImGui::TextDisabled("%u x %u at %d%%", previewSize.x, previewSize.y, static_cast<int>(std::round(imageScale * 100.f)));
        if (previewHovered) {
            ImGui::SameLine();
            ImGui::TextDisabled("   x %d  y %d", static_cast<int>(mouse.x), static_cast<int>(mouse.y));
        }
        if (hovered) {
            ImGui::SameLine();
            ImGui::TextDisabled("   %s", describe(*hovered).c_str());
        }
        if (using_) {
            ImGui::SameLine();
            ImGui::TextColored(Accent, previewKeys ? "   keys go to the view (click outside it to stop)" : "   in use: click the view");
        }
    }

    // ---- right: the inspector ----

    void Editor::inspector() {
        ImGui::BeginChild("##inspector", ImVec2(0.f, 0.f));
        if (!document) {
            ImGui::TextDisabled("No view is open.");
            ImGui::EndChild();
            return;
        }
        if (changedOnDisk) {
            ImGui::PushStyleColor(ImGuiCol_Text, Warning);
            ImGui::TextWrapped("%s.xml was changed on disk, and you have changes here too.", viewName.c_str());
            ImGui::PopStyleColor();
            if (ImGui::Button("Take the file's")) later.emplace_back([this] { reloadFromDisk(); });
            ImGui::SameLine();
            if (ImGui::Button("Keep mine")) changedOnDisk = false;
            ImGui::Separator();
        }
        if (!problem.empty()) {
            ImGui::PushStyleColor(ImGuiCol_Text, Bad);
            ImGui::TextWrapped("%s", problem.c_str());
            ImGui::PopStyleColor();
        }
        for (const auto& warning : warnings) {
            ImGui::PushStyleColor(ImGuiCol_Text, Warning);
            ImGui::TextWrapped("%s", warning.c_str());
            ImGui::PopStyleColor();
        }

        // the controller and the sample, which may not exist yet
        const auto controllerFile = preview.controllerFile();
        if (!std::filesystem::exists(controllerFile)) {
            ImGui::TextColored(Dim, "No controller: %s.lua", preview.controllerName().c_str());
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("scripts/lua/ui/%s.lua", preview.controllerName().c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton("Make it")) {
                const auto name = preview.controllerName();
                spit(controllerFile, std::format("-- The {0} view's controller (assets/screens/{0}.xml, UI_SCREENS.md).\n"
                                                 "ui.controller(\"{0}\", {{\n"
                                                 "    initialize = function(self)\n"
                                                 "    end,\n"
                                                 "}})\n",
                                                 name));
                status = std::format("Made scripts/lua/ui/{}.lua", name);
            }
        }
        if (!preview.hasSample()) {
            ImGui::TextColored(Dim, "No sample data: %s.lua", viewName.c_str());
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("tools/ui_editor/samples/%s.lua: what the game would write into its model", viewName.c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton("Make one")) {
                spit(preview.sampleFile(), std::format("-- What the game would write into the {0} view's model, for the UI editor's preview.\n"
                                                       "return {{\n"
                                                       "    model = {{\n"
                                                       "    }},\n"
                                                       "}}\n",
                                                       viewName));
                status = std::format("Made tools/ui_editor/samples/{}.lua", viewName);
            }
        }

        if (!selected) {
            ImGui::TextDisabled("Pick a node in the tree or the preview.");
            ImGui::EndChild();
            return;
        }
        XmlNode& node = *selected;
        const auto kind = kindOf(node);
        const Node* built = builtFor(node);

        // where it is
        std::vector<XmlNode*> path;
        for (XmlNode* at = node.parent; at; at = at->parent) path.push_back(at);
        std::ranges::reverse(path);
        for (auto* step : path) {
            ImGui::PushID(step);
            if (ImGui::SmallButton(step->name.c_str())) {
                select(step);
                reveal = true;
            }
            ImGui::PopID();
            ImGui::SameLine(0.f, 2.f);
            ImGui::TextDisabled(">");
            ImGui::SameLine(0.f, 2.f);
        }
        ImGui::TextColored(Accent, "%s", node.name.c_str());

        // its kind, which can change
        ImGui::SetNextItemWidth(-1.f);
        if (ImGui::BeginCombo("##kind", node.name.c_str())) {
            for (std::size_t i = 0; i < ui::graph::KindCount; ++i) {
                const auto option = static_cast<Kind>(i);
                const std::string name(ui::graph::kindName(option));
                if (ImGui::Selectable(name.c_str(), node.name == name) && node.name != name) {
                    later.emplace_back([this, target = &node, option] { changeKind(*target, option); });
                }
            }
            ImGui::EndCombo();
        }
        if (kind) ImGui::TextWrapped("%s", std::string(kindHelp(*kind)).c_str());
        else if (node.name != "children") ImGui::TextColored(Bad, "<%s> is not a kind of node", node.name.c_str());
        if (built) ImGui::TextDisabled("laid out at %g, %g, %g x %g", built->x, built->y, built->width, built->height);
        else ImGui::TextDisabled("not shown now");
        ImGui::Checkbox("Every property", &showEveryProperty);

        const auto parentKind = node.parent ? kindOf(*node.parent) : std::nullopt;
        const bool root = node.parent == nullptr;
        std::set<std::string> listed;
        for (const Group group : {Group::Identity, Group::Content, Group::Layout, Group::Look, Group::Behaviour, Group::Events}) {
            std::vector<const AttributeInfo*> rows;
            for (const auto& attribute : allAttributes()) {
                if (attribute.group != group) continue;
                const bool set = node.has(attribute.name) || (attribute.name == "text" && node.textChild());
                if (attribute.name == "fx:controller" && !root && !set) continue;
                if (set || showEveryProperty || (kind && matters(attribute, *kind, parentKind, root))) rows.push_back(&attribute);
                listed.insert(attribute.name);
            }
            if (rows.empty()) continue;
            if (!ImGui::CollapsingHeader(std::string(groupName(group)).c_str(), ImGuiTreeNodeFlags_DefaultOpen)) continue;
            if (ImGui::BeginTable(std::string(groupName(group)).c_str(), 2, ImGuiTableFlags_SizingFixedFit)) {
                ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed, 150.f);
                ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
                for (const auto* attribute : rows) attributeRow(node, *attribute, built);
                ImGui::EndTable();
            }
        }
        // what the editor doesn't know (the game warns about these)
        std::vector<AttributeInfo> others;
        for (const auto& attribute : node.attributes) {
            if (!listed.contains(attribute.name) && !attribute.name.starts_with("xmlns")) {
                others.push_back({.name = attribute.name, .group = Group::Content, .input = Input::Text, .prop = std::nullopt, .help = "Not a property the game knows."});
            }
        }
        if (!others.empty() && ImGui::CollapsingHeader("Unknown", ImGuiTreeNodeFlags_DefaultOpen)) {
            if (ImGui::BeginTable("unknown", 2, ImGuiTableFlags_SizingFixedFit)) {
                ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthFixed, 150.f);
                ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
                for (const auto& attribute : others) attributeRow(node, attribute, built);
                ImGui::EndTable();
            }
        }
        ImGui::EndChild();
    }

    void Editor::attributeRow(XmlNode& node, const AttributeInfo& attribute, const Node* built) {
        const std::string& name = attribute.name;
        XmlNode* words = name == "text" ? node.textChild() : nullptr;
        const bool set = node.has(name) || words;
        std::string value = words ? words->name : node.get(name);
        const auto apply = [&](const std::string& to) {
            if (words) {
                words->name = to;
                words->raw.clear();
            } else {
                node.set(name, to);
            }
            updatePreview();
        };
        const auto erase = [&] {
            if (words) {
                words->name.clear();
                words->raw.clear();
                std::erase_if(node.children, [&](const auto& child) { return child.get() == words; });
            } else {
                node.erase(name);
            }
            updatePreview();
        };

        // what it is now in the preview: the stylesheet's, the controller's or a binding's
        std::string hint;
        std::string now;
        if (built) {
            if (attribute.prop) {
                const auto index = static_cast<std::size_t>(*attribute.prop);
                const auto type = ui::graph::info(*attribute.prop).type;
                if (!set && !std::holds_alternative<std::monostate>(built->set[index])) hint = valueText(built->set[index], type) + "  (the controller's)";
                else if (!set && !std::holds_alternative<std::monostate>(built->styled[index])) hint = valueText(built->styled[index], type) + "  (stylesheet)";
                if (set && value.find("${") != std::string::npos) now = valueText(built->valueOf(*attribute.prop), type);
            } else if (value.find("${") != std::string::npos || !set) {
                if (name == "text" && !built->text.empty()) (set ? now : hint) = built->text;
                else if (name == "value" && (built->kind == Kind::Slider || built->kind == Kind::Bar || built->kind == Kind::ComboBox)) {
                    (set ? now : hint) = std::format("{}", built->value);
                } else if (name == "selected" && set) now = built->selected ? "true" : "false";
                else if (name == "image" && set) {
                    if (const auto* number = std::get_if<int>(&built->image)) now = std::format("picture {}", *number);
                    else now = std::get<std::string>(built->image);
                } else if (name == "tooltip" && set) now = built->tooltip;
                else if (name == "styleClass" && set) {
                    for (const auto& word : built->classes) now += (now.empty() ? "" : " ") + word;
                }
            }
        }

        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        if (set) ImGui::TextUnformatted(name.c_str());
        else ImGui::TextColored(Dim, "%s", name.c_str());
        if (ImGui::IsItemHovered() && !attribute.help.empty()) ImGui::SetTooltip("%s", attribute.help.c_str());

        ImGui::TableSetColumnIndex(1);
        ImGui::PushID(name.c_str());
        auto choices = choicesFor(attribute.input);
        if (attribute.input == Input::Handler) {
            for (const auto& function : preview.controllerFunctions()) choices.push_back("#" + function);
        } else if (attribute.input == Input::ViewName) {
            choices = views;
        }
        const bool color = attribute.input == Input::Color;
        const float buttons = (choices.empty() ? 0.f : ImGui::GetFrameHeight() + 2.f) + (color ? ImGui::GetFrameHeight() + 2.f : 0.f) +
                              (set ? ImGui::GetFrameHeight() + 2.f : 0.f);
        ImGui::SetNextItemWidth(std::max(60.f, ImGui::GetContentRegionAvail().x - buttons));
        // typed in: shown at once, one undo step for the whole typing
        const bool changed = ImGui::InputTextWithHint("##value", hint.c_str(), &value);
        if (ImGui::IsItemActivated()) editStart = document->write();
        if (changed) apply(value);
        if (ImGui::IsItemDeactivated()) {
            if (value.empty() && set && attribute.name != "text") erase();
            finishTyping();
        }
        if (color) {
            ImGui::SameLine(0.f, 2.f);
            const auto shown = value.empty() ? hint.substr(0, hint.find(' ')) : value;
            const auto parsed = ui::graph::parseColor(shown);
            const ImVec4 swatch = parsed ? ImVec4(parsed->r / 255.f, parsed->g / 255.f, parsed->b / 255.f, parsed->a / 255.f) : ImVec4(0, 0, 0, 0);
            if (ImGui::ColorButton("##swatch", swatch, ImGuiColorEditFlags_AlphaPreviewHalf)) ImGui::OpenPopup("picker");
            if (ImGui::BeginPopup("picker")) {
                float rgba[4] = {swatch.x, swatch.y, swatch.z, swatch.w};
                if (ImGui::ColorPicker4("##pick", rgba, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf)) {
                    // the whole time the picker is open is one undo step
                    if (!editStart) editStart = document->write();
                    const auto byte = [](const float f) { return static_cast<int>(std::round(std::clamp(f, 0.f, 1.f) * 255.f)); };
                    apply(rgba[3] >= 1.f ? std::format("#{:02x}{:02x}{:02x}", byte(rgba[0]), byte(rgba[1]), byte(rgba[2]))
                                         : std::format("#{:02x}{:02x}{:02x}{:02x}", byte(rgba[0]), byte(rgba[1]), byte(rgba[2]), byte(rgba[3])));
                }
                ImGui::EndPopup();
            } else if (editStart && !ImGui::IsAnyItemActive()) {
                finishTyping();
            }
        }
        if (!choices.empty()) {
            ImGui::SameLine(0.f, 2.f);
            if (ImGui::ArrowButton("##choices", ImGuiDir_Down)) ImGui::OpenPopup("choices");
            if (ImGui::BeginPopup("choices")) {
                for (const auto& choice : choices) {
                    if (color) {
                        const auto swatch = colorOf(choice);
                        const auto at = ImGui::GetCursorScreenPos();
                        const float side = ImGui::GetTextLineHeight();
                        ImGui::GetWindowDrawList()->AddRectFilled(at, ImVec2(at.x + side, at.y + side), swatch);
                        ImGui::Dummy(ImVec2(side, side));
                        ImGui::SameLine();
                    }
                    if (ImGui::Selectable(choice.c_str(), choice == value)) {
                        checkpoint();
                        apply(choice);
                    }
                }
                ImGui::EndPopup();
            }
        }
        if (set) {
            ImGui::SameLine(0.f, 2.f);
            if (ImGui::Button("x", ImVec2(ImGui::GetFrameHeight(), 0.f))) {
                checkpoint();
                erase();
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("Remove it (the stylesheet's, or nothing, then)");
        }
        // what a binding shows now, and a handler the controller lacks
        if (!now.empty()) ImGui::TextColored(Dim, "= %s", now.c_str());
        if (attribute.input == Input::Handler && set) {
            const auto function = handlerName(value);
            const auto functions = preview.controllerFunctions();
            if (!function.empty() && !std::ranges::contains(functions, function)) {
                ImGui::TextColored(Warning, "%s.lua has no function %s", preview.controllerName().c_str(), function.c_str());
            }
        }
        ImGui::PopID();
    }

    // ---- right: the model and the log ----

    void Editor::modelPanel() {
        ImGui::BeginChild("##model");
        ImGui::TextColored(Dim, "self.model of %s, as its bindings read it now", viewName.c_str());
        const sol::table model = preview.model();
        if (!model.valid()) {
            ImGui::TextDisabled("(no model)");
            ImGui::EndChild();
            return;
        }
        std::set<const void*> seen;
        std::function<void(const sol::table&, int)> show = [&](const sol::table& table, const int depth) {
            if (depth > 8 || !seen.insert(table.pointer()).second) {
                ImGui::TextDisabled("...");
                return;
            }
            std::vector<std::pair<sol::object, sol::object>> entries;
            for (const auto& [key, value] : table) {
                entries.emplace_back(key, value);
                if (entries.size() > 400) break;
            }
            // numbers first, in order, then names
            std::ranges::sort(entries, [](const auto& a, const auto& b) {
                const bool an = a.first.get_type() == sol::type::number, bn = b.first.get_type() == sol::type::number;
                if (an != bn) return an;
                if (an) return a.first.template as<double>() < b.first.template as<double>();
                return ui_editor::keyText(a.first) < ui_editor::keyText(b.first);
            });
            for (const auto& [key, value] : entries) {
                const auto keyText = ui_editor::keyText(key);
                switch (value.get_type()) {
                    case sol::type::table:
                        if (ImGui::TreeNode(value.pointer(), "%s", keyText.c_str())) {
                            show(value.as<sol::table>(), depth + 1);
                            ImGui::TreePop();
                        }
                        break;
                    case sol::type::string: ImGui::BulletText("%s = \"%s\"", keyText.c_str(), value.as<std::string>().c_str()); break;
                    case sol::type::number: ImGui::BulletText("%s = %g", keyText.c_str(), value.as<double>()); break;
                    case sol::type::boolean: ImGui::BulletText("%s = %s", keyText.c_str(), value.as<bool>() ? "true" : "false"); break;
                    case sol::type::function: ImGui::BulletText("%s = function", keyText.c_str()); break;
                    default: ImGui::BulletText("%s = (%s)", keyText.c_str(), sol::type_name(value.lua_state(), value.get_type()).c_str()); break;
                }
            }
        };
        show(model, 0);
        ImGui::EndChild();
    }

    void Editor::logPanel() {
        ImGui::BeginChild("##log");
        if (ImGui::Button("Clear")) {
            const auto lines = engine::logging::recentLines();
            logLast = lines.empty() ? std::string{} : lines.back().text;
            preview.clearNotes();
        }
        ImGui::SameLine();
        ImGui::Checkbox("Info too", &showInfo);
        ImGui::SeparatorText("What the view asked the game for");
        if (preview.notes().empty()) ImGui::TextDisabled("(nothing yet: use the view)");
        for (const auto& note : preview.notes()) ImGui::BulletText("%s", note.c_str());
        ImGui::SeparatorText("Log");
        const auto lines = engine::logging::recentLines();
        std::size_t from = 0;
        if (!logLast.empty()) {
            for (std::size_t i = lines.size(); i-- > 0;) {
                if (lines[i].text == logLast) {
                    from = i + 1;
                    break;
                }
            }
        }
        for (std::size_t i = from; i < lines.size(); ++i) {
            const auto& line = lines[i];
            if (line.level == engine::logging::Level::Info && !showInfo) continue;
            const auto& colour = line.level == engine::logging::Level::Error ? Bad : line.level == engine::logging::Level::Warn ? Warning : Dim;
            ImGui::PushStyleColor(ImGuiCol_Text, colour);
            ImGui::TextWrapped("%s", line.text.c_str());
            ImGui::PopStyleColor();
        }
        ImGui::EndChild();
    }

    // ---- questions ----

    void Editor::modals() {
        const auto unsaved = [&](const char* title, const std::string& question, const std::function<void()>& then, const std::function<void()>& cancel) {
            if (!ImGui::IsPopupOpen(title)) ImGui::OpenPopup(title);
            if (ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::TextUnformatted(question.c_str());
                if (ImGui::Button("Save")) {
                    if (save()) then();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button("Don't save")) {
                    then();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
                if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) {
                    cancel();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::EndPopup();
            }
        };
        if (!wantedView.empty()) {
            unsaved("Unsaved changes##view", std::format("{} has changes that aren't saved.", viewName),
                    [this] {
                        const auto name = wantedView;
                        wantedView.clear();
                        later.emplace_back([this, name] {
                            savedText = document ? document->write() : savedText; // don't ask again
                            open(name);
                        });
                    },
                    [this] { wantedView.clear(); });
        } else if (askingQuit) {
            unsaved("Unsaved changes##quit", std::format("{} has changes that aren't saved.", viewName),
                    [this] {
                        askingQuit = false;
                        quitting = true;
                    },
                    [this] { askingQuit = false; });
        }

        if (askingNewView) {
            ImGui::OpenPopup("New view");
            askingNewView = false;
            newViewName.clear();
        }
        if (ImGui::BeginPopupModal("New view", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::TextUnformatted("Its name (letters, digits and _): the file assets/screens/<name>.xml");
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            ImGui::InputText("##name", &newViewName);
            const bool taken = std::ranges::contains(views, newViewName);
            const bool good = validName(newViewName) && !taken;
            if (taken) ImGui::TextColored(Bad, "There is a view of that name");
            ImGui::BeginDisabled(!good || dirty());
            if (ImGui::Button("Make it") || (good && !dirty() && ImGui::IsKeyPressed(ImGuiKey_Enter))) {
                const auto name = newViewName;
                later.emplace_back([this, name] {
                    const auto text = std::format("<!-- {0}: what it shows, and who shows it. Controller: scripts/lua/ui/{0}.lua. -->\n"
                                                  "<StackPane>\n"
                                                  "  <VBox styleClass=\"panel\" prefWidth=\"480\" maxHeight=\"USE_PREF_SIZE\">\n"
                                                  "    <Label text=\"{1}\" styleClass=\"title\"/>\n"
                                                  "  </VBox>\n"
                                                  "</StackPane>\n",
                                                  name, [&] {
                                                      std::string upper = name;
                                                      for (auto& c : upper) c = c == '_' ? ' ' : static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                                                      return upper;
                                                  }());
                    auto parsed = ViewDocument::parse(text);
                    if (!parsed) return;
                    viewName = name;
                    document = std::move(*parsed);
                    savedText.clear();
                    onDisk = false;
                    changedOnDisk = false;
                    undoStack.clear();
                    redoStack.clear();
                    selected = document->root();
                    scanViews();
                    preview.show(name, document->previewText());
                    updatePreview();
                    status = std::format("New view {} (Save writes assets/screens/{}.xml)", name, name);
                });
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            if (dirty()) ImGui::TextColored(Warning, "Save or undo the changes to %s first", viewName.c_str());
            ImGui::SameLine();
            if (ImGui::Button("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape)) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    }
}
