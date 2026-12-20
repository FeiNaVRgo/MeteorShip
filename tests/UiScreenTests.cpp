// The UI's scene graph (UI_SCREENS.md): view files, the stylesheet, the panes' layout, the
// model's bindings, ui.controller, and the shipped views with their controllers.

#include "TestFramework.h"
#include "UiLook.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include <lua.hpp>
#include <sol/sol.hpp>

#include "engine/Scripting/ScriptManager.h"
#include "engine/Files/DataPath.h"
#include "ui/Lua/UiRegistry.h"
#include "ui/Graph/Css.h"
#include "ui/Graph/Layout.h"
#include "ui/Graph/Model.h"
#include "ui/Graph/ViewFile.h"

using namespace ms;
using namespace ms::ui::graph;

namespace {
    std::unique_ptr<Node> view(const std::string_view xml) {
        auto file = parseView(xml, "test");
        if (!file) std::printf("  view error: %s\n", file.error().c_str());
        CHECK(file.has_value());
        return file ? std::move(file->root) : std::make_unique<Node>();
    }

    bool refused(const std::string_view xml, const std::string_view part) {
        const auto file = parseView(xml, "test");
        if (file) return false;
        if (file.error().find(part) == std::string::npos) std::printf("  refused for: %s\n", file.error().c_str());
        return file.error().find(part) != std::string::npos;
    }

    bool has(const std::vector<std::string>& list, const std::string_view part) {
        return std::ranges::any_of(list, [&](const std::string& line) { return line.find(part) != std::string::npos; });
    }

    std::string fileText(const std::filesystem::path& file) {
        std::ifstream in(file, std::ios::binary);
        return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }

    // every letter 8 pixels wide, lines 16 tall with capitals 10 tall
    float letterWidth(nk_handle, float, const char*, const int length) { return 8.f * static_cast<float>(length); }

    class FakeToolkit final : public Toolkit {
        nk_user_font handle{};
        ui::draw::Font fake;

    public:
        FakeToolkit() {
            handle.height = 16.f;
            handle.width = letterWidth;
            fake.handle = &handle;
            fake.ascent = 12.f;
            fake.cap = 10.f;
        }
        const ui::draw::Font& font(FontId) const override { return fake; }
        const sf::Sprite* picture(const std::variant<int, std::string>&) const override { return nullptr; }
        struct nk_image dither() const override { return {}; }
    };

    void styled(Node& root, const std::string_view css) {
        std::vector<std::string> warnings;
        const auto sheet = parseStylesheet(css, warnings);
        for (const auto& warning : warnings) std::printf("  css warning: %s\n", warning.c_str());
        CHECK(warnings.empty());
        applyStyles(root, {&sheet});
    }
}

TEST(ui_view_files_build_nodes) {
    test::useGameLook();
    const auto root = view(R"(
        <StackPane fx:controller="menu" xmlns:fx="http://javafx.com/fxml">
          <VBox fx:id="panel" styleClass="panel wide" prefWidth="600" padding="8 16" spacing="4" alignment="TOP_CENTER">
            <Label text="SETTINGS" styleClass="title" textFill="cyan"/>
            <Label>VOLUME ${volume}%</Label>
            <Button text="BACK" onAction="#back" HBox.hgrow="ALWAYS" maxWidth="Infinity" StackPane.margin="2"/>
            <Slider value="${volume}" min="0" max="1" blockIncrement="0.05" onAction="#volume" visible="${!muted}"/>
            <ComboBox items="CPU, GPU" value="2"/>
            <Repeat items="${rows}"><Label text="${name}"/><Region styleClass="rule"/></Repeat>
          </VBox>
        </StackPane>)");
    CHECK(root->kind == Kind::StackPane && root->children.size() == 1);
    if (root->children.size() != 1) return;
    const auto& panel = *root->children[0];
    CHECK(panel.kind == Kind::VBox && panel.id == "panel" && panel.parent == root.get());
    CHECK(panel.hasClass("panel") && panel.hasClass("wide"));
    CHECK(panel.number(Prop::PrefWidth) == 600.f && panel.number(Prop::Spacing) == 4.f);
    CHECK(panel.insets(Prop::Padding) == (Insets{8.f, 16.f, 8.f, 16.f}));
    CHECK(panel.pos(Prop::Alignment) == (Pos{0.5f, 0.f}));
    CHECK(panel.children.size() == 6);
    if (panel.children.size() != 6) return;

    const auto& title = *panel.children[0];
    CHECK(title.kind == Kind::Label && title.text == "SETTINGS" && title.hasClass("label") && title.hasClass("title"));
    CHECK(title.color(Prop::TextFill).r == 127);
    const auto& volume = *panel.children[1];
    CHECK(volume.bindings.size() == 1 && std::get<Field>(volume.bindings[0].target) == Field::Text);
    CHECK(volume.bindings[0].source.parts.size() == 2 && volume.bindings[0].source.parts[0].literal == "VOLUME ");
    const auto& back = *panel.children[2];
    CHECK(back.hasClass("button") && back.handlers[static_cast<std::size_t>(Event::Action)] == "back");
    CHECK(back.flag(Prop::Hgrow) && back.number(Prop::MaxWidth) == Infinite && back.insets(Prop::Margin).top == 2.f);
    const auto& slider = *panel.children[3];
    CHECK(slider.number(Prop::Step) == 0.05f && slider.bindings.size() == 2);
    CHECK(std::get<Prop>(slider.bindings[1].target) == Prop::Visible && slider.bindings[1].source.single()->negated);
    const auto& combo = *panel.children[4];
    CHECK(combo.items == std::vector<std::string>({"CPU", "GPU"}) && combo.value == 2.0);
    const auto& repeat = *panel.children[5];
    CHECK(repeat.kind == Kind::Repeat && repeat.repeatItems->keys == std::vector<std::string>{"rows"});
    CHECK(repeat.children.empty() && repeat.repeatTemplate.size() == 2);

    // a copy is the same tree, parents set
    const auto copy = clone(*root);
    CHECK(copy->children[0]->children[2]->text == "BACK" && copy->children[0]->children[2]->parent == copy->children[0].get());
    CHECK(copy->find("panel") == copy->children[0].get());
}

TEST(ui_kinds_are_found_by_name_and_say_what_they_are) {
    std::string holders, clipping, mouse, boxless, keepsSize, texts, centred;
    for (const auto& row : Kinds) {
        CHECK(kindByName(row.name) == row.kind && kindName(row.kind) == row.name);
        const auto list = [&row](std::string& names, const bool is) { if (is) names += (names.empty() ? "" : " ") + std::string(row.name); };
        list(holders, row.holdsChildren);
        list(clipping, row.clips);
        list(mouse, row.takesMouse);
        list(boxless, !row.box);
        list(keepsSize, !row.grows);
        list(texts, row.showsText);
        list(centred, row.centersText);
    }
    CHECK(!kindByName("vbox") && !kindByName("")); // as written
    CHECK(holders == "Pane StackPane VBox HBox AnchorPane TilePane ScrollPane Repeat");
    CHECK(clipping == "ScrollPane Canvas");
    CHECK(mouse == "ScrollPane Button ToggleButton CheckBox Slider ComboBox");
    CHECK(boxless == "CheckBox Slider KeyCap Repeat");
    CHECK(keepsSize == "Label Button ToggleButton CheckBox ImageView KeyCap");
    CHECK(texts == "Label Button ToggleButton CheckBox ComboBox KeyCap TextField");
    CHECK(centred == "Button ToggleButton KeyCap");
    CHECK(info(Kind::Region).group == KindGroup::Pane && info(Kind::Canvas).group == KindGroup::Control);

    // what a node adds to its kind: clip="true"
    Node node;
    CHECK(!node.clips());
    node.setValue(Prop::Clip, Value{true});
    CHECK(node.clips());
    node = {};
    node.kind = Kind::Canvas;
    CHECK(node.clips());
}

TEST(ui_colours_are_written_as_they_are_read) {
    for (const auto* text : {"#00000000", "#0a0b0cff", "#ff8001fe"}) {
        const auto color = parseColor(text);
        CHECK(color && colorText(*color) == text);
    }
    CHECK(colorText(parseColor("#123456").value_or(nk_color{})) == "#123456ff");
}

TEST(ui_view_files_refuse_what_they_cant_build) {
    test::useGameLook();
    CHECK(refused("<VBox><Buton/></VBox>", "line 1: <Buton> is not a kind of node"));
    CHECK(refused("<VBox><Label><Label/></Label></VBox>", "<Label> can't hold other nodes"));
    CHECK(refused("<VBox prefWidth='wide'/>", "can't be read"));
    CHECK(refused("<VBox><Button onAction='back'/></VBox>", "after a #"));
    CHECK(refused("<VBox><Repeat/></VBox>", "needs items"));
    CHECK(refused("<VBox><Repeat items='rows'/></VBox>", "one ${list}"));
    CHECK(refused("<ScrollPane><VBox/><VBox/></ScrollPane>", "holds one node"));
    CHECK(refused("<VBox><Label text='${open'/></VBox>", "without"));
    CHECK(refused("<VBox fx:id='a b'/>", "letters, digits"));
    CHECK(refused("<VBox>", "not readable XML"));

    auto file = parseView("<VBox colour='cyan' style='-fx-colour: x'><Label>A</Label>words</VBox>", "test");
    CHECK(file.has_value());
    if (!file) return;
    CHECK(has(file->warnings, "has no property 'colour'"));
    CHECK(has(file->warnings, "-fx-colour is not a property"));
    CHECK(has(file->warnings, "shows no text of its own"));
}

TEST(ui_stylesheets_match_by_specificity_and_state) {
    test::useGameLook();
    std::vector<std::string> warnings;
    const auto sheet = parseStylesheet(R"(
        /* comments are left out */
        .button { -fx-text-fill: ink; -fx-pref-height: 40; }
        .button.secondary { -fx-text-fill: cyan; }
        .button:hover { -fx-text-fill: white; }
        #back { -fx-pref-height: 30; }
        .panel Label { -fx-font: label; }
        Button, Label { -ms-halo: true; }
        .broken { -fx-colour: red; -fx-pref-width: wide; }
        .bad:wiggle { -fx-opacity: 1; }
    )", warnings);
    CHECK(has(warnings, "-fx-colour is not a property"));
    CHECK(has(warnings, "-fx-pref-width: \"wide\" can't be read"));
    CHECK(has(warnings, ":wiggle is not a pseudo-class"));
    CHECK(sheet.rules.size() == 7);

    auto root = view(R"(<VBox styleClass="panel"><Button fx:id="back" styleClass="secondary"/><Label style="-fx-font: number"/><Button/></VBox>)");
    applyStyles(*root, {&sheet});
    auto& back = *root->children[0];
    auto& label = *root->children[1];
    auto& plain = *root->children[2];
    // .button.secondary beats .button; #back beats both
    CHECK(back.color(Prop::TextFill).r == 127 && back.number(Prop::PrefHeight) == 30.f && back.flag(Prop::Halo));
    CHECK(plain.color(Prop::TextFill).r == 3 && plain.number(Prop::PrefHeight) == 40.f);
    // style="" beats the sheet
    CHECK(label.choice(Prop::Font) == static_cast<int>(FontId::Number));
    // :hover once it is hovered: .button:hover (two) ties .button.secondary and comes later
    back.pseudo |= PseudoState::Hover;
    back.styleDirty = true;
    plain.pseudo |= PseudoState::Hover;
    plain.styleDirty = true;
    applyStyles(*root, {&sheet});
    CHECK(back.color(Prop::TextFill).r == 255 && plain.color(Prop::TextFill).r == 255);
    // a value set on the node beats the stylesheet
    plain.setValue(Prop::PrefHeight, Value{12.f});
    CHECK(plain.number(Prop::PrefHeight) == 12.f);
    // :disabled comes from the node or its parents
    root->setValue(Prop::Disable, Value{true});
    CHECK((stateOf(back) & PseudoState::Disabled) != 0);
}

TEST(ui_panes_lay_out_like_javafx) {
    test::useGameLook();
    FakeToolkit toolkit;
    auto root = view(R"(
        <StackPane>
          <VBox fx:id="panel" prefWidth="200" padding="10" spacing="5">
            <Label fx:id="title" text="TITLE"/>
            <HBox fx:id="row" spacing="4">
              <Label fx:id="name" text="AB"/>
              <Region fx:id="grow" HBox.hgrow="ALWAYS"/>
              <Label fx:id="end" text="XYZ"/>
            </HBox>
            <Label fx:id="narrow" text="NO" maxWidth="USE_PREF_SIZE"/>
          </VBox>
          <Label fx:id="corner" text="C" StackPane.alignment="BOTTOM_RIGHT" StackPane.margin="0 6 4 0"/>
        </StackPane>)");
    layout(*root, 0.f, 0.f, 800.f, 600.f, toolkit);
    const auto& panel = *root->find("panel");
    // a StackPane centres a child at its preferred size: 200 wide, 10 + 16 + 5 + 16 + 5 + 16 + 10 tall
    CHECK(panel.width == 200.f && panel.height == 78.f);
    CHECK(panel.x == 300.f && panel.y == 261.f);
    // a VBox stretches panes across; labels (and buttons) keep their preferred width, as in JavaFX
    CHECK(root->find("title")->width == 40.f && root->find("title")->x == 310.f && root->find("title")->y == 271.f);
    CHECK(root->find("narrow")->width == 16.f);
    // an HBox gives what is left over to what grows
    const auto& row = *root->find("row");
    CHECK(row.width == 180.f && row.y == 292.f && root->find("name")->width == 16.f && root->find("end")->width == 24.f);
    CHECK(root->find("grow")->x == 330.f && root->find("grow")->width == 180.f - 16.f - 24.f - 8.f);
    CHECK(root->find("end")->x == 490.f - 24.f);
    // alignment and margin in a StackPane
    const auto& corner = *root->find("corner");
    CHECK(corner.x == 800.f - 6.f - 8.f && corner.y == 600.f - 4.f - 16.f);
}

TEST(ui_repeats_and_styles_follow_the_model) {
    test::useGameLook();
    sol::state lua;
    lua.open_libraries(sol::lib::base);
    lua.script(R"(model = { rows = { { name = "A" }, { name = "B" } }, title = "T", hidden = false })");
    lua_State* state = lua.lua_state();
    sol::table(lua["model"]).push();
    const int top = lua_gettop(state);
    Scope scope(state, top);

    auto root = view(R"(<VBox><Label text="${title}" visible="${!hidden}"/><Repeat items="${rows}"><Label text="${name} of ${title}"/></Repeat></VBox>)");
    // what the stage's bind step does for these three (Stage.cpp): text, a flag, a Repeat's items
    const Template words = root->children[0]->bindings[0].source;
    CHECK(scope.text(words) == "T");
    CHECK(scope.truthy(*root->children[0]->bindings[1].source.single()));
    const auto texts = scope.texts(Path{{"rows"}, false});
    CHECK(texts.size() == 2 && texts[0] == "[table]");
    // rows first, then the model
    sol::table(lua["model"]["rows"][2]).push();
    scope.enter(lua_gettop(state));
    CHECK(scope.text(root->children[1]->repeatTemplate[0]->bindings[0].source) == "B of T");
    scope.leave();
    lua_settop(state, top - 1);
}

TEST(ui_model_reads_and_writes_raw_tables) {
    test::useGameLook();
    sol::state lua;
    lua.open_libraries(sol::lib::base, sol::lib::math);
    lua.script(R"(data = { name = "Vex", count = 80, part = 0.25, whole = 80.0, off = false, list = { "CPU", 3 } })");
    lua_State* state = lua.lua_state();
    sol::table(lua["data"]).push();
    const int top = lua_gettop(state);
    Scope scope(state, top);
    const auto words = parseTemplate("${name}: ${count}, ${part}, ${whole}, ${off}, [${missing}] ${list.2}");
    CHECK(words.has_value() && scope.text(*words) == "Vex: 80, 0.25, 80, false, [] 3");
    CHECK(scope.number(Path{{"part"}, false}) == 0.25 && scope.number(Path{{"name"}, false}, 7.0) == 7.0);
    CHECK(!scope.truthy(Path{{"off"}, false}) && scope.truthy(Path{{"off"}, true}));
    CHECK(scope.texts(Path{{"list"}, false}) == std::vector<std::string>({"CPU", "3"}));

    {
        const TableWriter out(state, top);
        out.integer("wave", 3);
        out.text("note", "in 6s");
        out.clear("name");
        out.handle("icon", 0);
        const auto turrets = out.table("turrets");
        for (int i = 1; i <= 3; ++i) turrets.item(i).integer("index", i);
        turrets.resize(3);
    }
    CHECK(lua_gettop(state) == top);
    lua.script("first = data.turrets[1]; first.look = 'cyan'");
    {
        const TableWriter out(state, top);
        out.table("turrets").resize(1);
    }
    CHECK(lua.script("return data.wave == 3 and math.type(data.wave) == 'integer' and data.note == 'in 6s' and data.name == nil "
                     "and data.turrets[1] == first and first.look == 'cyan' and #data.turrets == 1").get<bool>());
    lua_settop(state, top - 1);
}

TEST(ui_look_files_give_fonts_colours_and_roles) {
    const auto look = ui::parseLook(R"({
        "_comment": "a test look",
        "fonts": { "body": { "file": "a.ttf", "size": 18, "cap": 9 }, "mono": { "size": 13 } },
        "glyphs": ["0020-007E", "2212"],
        "colors": { "sky": "#102030", "glow": "#ffffff80" },
        "roles": { "accent": "glow", "text": "#e0e0e0" },
        "dither": "sky"
    })", "test");
    const auto& body = look.fonts[static_cast<std::size_t>(FontId::Body)];
    CHECK(body.file == "a.ttf" && body.size == 18.f && body.cap == 9.f);
    // a font left out is body's; mono has no file (Nuklear's own)
    CHECK(look.fonts[static_cast<std::size_t>(FontId::Title)].file == "a.ttf");
    CHECK(look.fonts[static_cast<std::size_t>(FontId::Mono)].file.empty());
    CHECK((look.glyphs == std::vector<nk_rune>{0x20, 0x7E, 0x2212, 0x2212, 0}));
    const auto sky = look.theme.find("SKY");
    CHECK(sky && sky->r == 0x10 && sky->g == 0x20 && sky->b == 0x30 && sky->a == 255);
    CHECK(look.theme.accent.a == 0x80 && look.theme.text.r == 0xe0);
    CHECK(look.dither.b == 0x30);
}

TEST(ui_look_files_refuse_what_they_dont_know) {
    const auto refuses = [](const char* json, const std::string_view part) {
        try {
            (void)ui::parseLook(json, "test");
        } catch (const std::exception& error) {
            if (std::string_view(error.what()).find(part) != std::string_view::npos) return true;
            std::printf("  refused for: %s\n", error.what());
        }
        return false;
    };
    CHECK(refuses(R"({ "roles": { "acent": "#ffffff" } })", "no role 'acent'"));
    CHECK(refuses(R"({ "fonts": { "heading": { "size": 20 } } })", "no font 'heading'"));
    CHECK(refuses(R"({ "fonts": { "body": { "file": "a.ttf", "sise": 20 } } })", "no 'sise'"));
    CHECK(refuses(R"({ "colors": { "sky": "blue" } })", "colors.sky"));
    CHECK(refuses(R"({ "roles": { "text": "nothing-named-so" } })", "roles.text"));
    CHECK(refuses(R"({ "glyphs": ["00FF-0020"] })", "ends before it starts"));
    CHECK(refuses(R"({ "colour": {} })", "no 'colour'"));
    // the shipped look reads cleanly and names every colour the views use
    CHECK(ui::readLook().theme.find("panel-fill").has_value());
}

TEST(ui_controller_accepts_only_what_it_can_use) {
    test::useGameLook();
    sol::state lua;
    lua.open_libraries(sol::lib::base, sol::lib::string, sol::lib::table);
    ui::lua::installUiRegistry(lua);
    const auto defines = [&](const std::string& code) { return lua.safe_script(code, sol::script_pass_on_error).valid(); };
    CHECK(defines("ui.controller('menu', { initialize = function(self) end, play = function(self, event) end, ROWS = 3 })"));
    CHECK(!defines("ui.controller('bad name', {})"));
    CHECK(!defines("ui.controller('x', 'not a table')"));
    CHECK(!defines("ui.controller('x', { update = 3 })"));
    CHECK(!defines("ui.controller('x', { model = {} })"));
    CHECK(!defines("ui.controller('x', { 'unnamed' })"));
    CHECK(lua["ui"]["controllers"]["menu"].valid() && !lua["ui"]["controllers"]["x"].valid());
    ui::lua::installUiRegistry(lua);
    CHECK(lua["ui"]["controllers"]["menu"].valid());
}

TEST(ui_shipped_views_read_cleanly_and_match_their_controllers) {
    test::useGameLook();
    const auto folder = engine::files::dataPath("assets/screens");
    std::vector<std::string> warnings;
    (void)parseStylesheet(fileText(folder / "style.css"), warnings);
    for (const auto& warning : warnings) std::printf("  style.css: %s\n", warning.c_str());
    CHECK(warnings.empty());

    engine::scripting::ScriptManager scripts;
    ui::lua::installUiRegistry(scripts.state());
    int views = 0;
    for (const auto& entry : std::filesystem::directory_iterator(folder)) {
        if (entry.path().extension() != ".xml") continue;
        ++views;
        const auto name = entry.path().stem().string();
        const auto file = parseView(fileText(entry.path()), name);
        if (!file) std::printf("  %s: %s\n", name.c_str(), file.error().c_str());
        CHECK(file.has_value());
        if (!file) continue;
        for (const auto& warning : file->warnings) std::printf("  %s: %s\n", name.c_str(), warning.c_str());
        CHECK(file->warnings.empty());

        // its controller has a function for every #handler the view names, those of the
        // parts it includes too
        std::set<std::string> handlers;
        std::vector<std::unique_ptr<Node>> parts;
        std::function<void(const Node&, int)> collect = [&](const Node& node, const int depth) {
            for (const auto& handler : node.handlers) {
                if (!handler.empty()) handlers.insert(handler);
            }
            if (node.kind == Kind::Include) {
                const auto path = folder / (node.includeSource + ".xml");
                const bool exists = std::filesystem::exists(path);
                if (!exists) std::printf("  %s: <Include source=\"%s\">: there is no such view\n", name.c_str(), node.includeSource.c_str());
                CHECK(exists);
                if (!exists || depth > 8) return;
                auto part = parseView(fileText(path), node.includeSource);
                CHECK(part.has_value());
                if (!part) return;
                collect(*part->root, depth + 1);
                parts.push_back(std::move(part->root));
            }
            for (const auto& child : node.children) collect(*child, depth);
            for (const auto& child : node.repeatTemplate) collect(*child, depth);
        };
        collect(*file->root, 0);
        const auto script = "scripts/lua/ui/" + file->controller + ".lua";
        // a part with no controller of its own is checked with the views that include it
        if (!std::filesystem::exists(engine::files::dataPath(script))) continue;
        bool loaded = true;
        try {
            (void)scripts.load(script);
        } catch (const std::exception& error) {
            std::printf("  %s\n", error.what());
            loaded = false;
        }
        CHECK(loaded);
        const sol::optional<sol::table> controller = scripts.state()["ui"]["controllers"][file->controller];
        CHECK(controller.has_value());
        if (!controller) continue;
        for (const auto& handler : handlers) {
            const bool there = (*controller)[handler].get_type() == sol::type::function;
            if (!there) std::printf("  %s: no function %s in %s\n", name.c_str(), handler.c_str(), script.c_str());
            CHECK(there);
        }
    }
    CHECK(views >= 16);
}
