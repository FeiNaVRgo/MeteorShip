#include "ui_editor/Preview.h"

#include <algorithm>
#include <format>
#include <fstream>
#include <iterator>
#include <system_error>

#include <glad/glad.h>
#include <SFML/Graphics/RenderWindow.hpp>
#include <sol/sol.hpp>

#include "engine/Scripting/ScriptManager.h"
#include "ui/Nuklear/Nk.h"
#include "engine/Utility/DataPath.h"
#include "engine/Utility/Log.h"
#include "ui/Lua/lua_ui_bindings.h"
#include "ui/Lua/UiRegistry.h"
#include "ui/Graph/Stage.h"
#include "ui/Graph/ViewFile.h"

namespace ms::ui_editor {
    namespace graph = ui::graph;

    namespace {
        constexpr const char* ControllerFolder = "scripts/lua/ui";
        constexpr const char* SampleFolder = "tools/ui_editor/samples";
        constexpr std::size_t MostNotes = 200;

        std::optional<std::string> slurp(const std::filesystem::path& file) {
            std::ifstream in(file, std::ios::binary);
            if (!in) return std::nullopt;
            return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        }

        // a Lua file run in the global environment (stand-ins set globals there); its result
        sol::object runFile(sol::state& lua, const std::string& path) {
            const auto file = engine::utility::dataPath(path);
            const auto code = slurp(file);
            if (!code) return sol::make_object(lua, sol::lua_nil);
            auto result = lua.safe_script(*code, sol::script_pass_on_error, "@" + path);
            if (!result.valid()) {
                const sol::error error = result;
                engine::logging::error("{}: {}", path, error.what());
                return sol::make_object(lua, sol::lua_nil);
            }
            return result.return_count() > 0 ? result.get<sol::object>() : sol::make_object(lua, sol::lua_nil);
        }

        std::vector<std::filesystem::path> luaFiles(const std::filesystem::path& folder, const bool deep) {
            std::vector<std::filesystem::path> files;
            std::error_code error;
            if (!std::filesystem::is_directory(folder, error)) return files;
            const auto take = [&](const std::filesystem::directory_entry& entry) {
                if (entry.is_regular_file() && entry.path().extension() == ".lua") files.push_back(entry.path());
            };
            if (deep) {
                for (const auto& entry : std::filesystem::recursive_directory_iterator(folder, error)) take(entry);
            } else {
                for (const auto& entry : std::filesystem::directory_iterator(folder, error)) take(entry);
            }
            std::ranges::sort(files);
            return files;
        }
    }

    struct Preview::Live {
        struct Shown {
            graph::Stage::ViewId id = 0;
            std::string name;
            sol::protected_function update; // its sample's, as the scene writes its model every frame
        };
        // declared first, so it closes last
        std::unique_ptr<engine::scripting::ScriptManager> scripts;
        std::unique_ptr<graph::Stage> stage;
        std::vector<Shown> shown; // under it, then the view itself
    };

    Preview::Preview(sf::RenderWindow& target)
        : window(target), nuklear(target, [this](nk_font_atlas& atlas) { look.addFonts(atlas); }) {
        look.fontsBaked();
        if (const auto* body = look.font(graph::FontId::Body).handle) nk_style_set_font(nuklear.context(), body);
        // the layer the views are drawn in draws nothing itself (as the game's)
        auto& layer = nuklear.context()->style.window;
        layer.fixed_background = nk_style_item_color(ui::draw::Clear);
        layer.background = ui::draw::Clear;
        layer.border = 0.f;
        layer.padding = nk_vec2(0.f, 0.f);
        // hard edges: the look is pixel art
        nuklear.setAntiAliasing(false);
        assets.loadAssets();
        look.setPictures([this](const std::string_view sprite) { return assets.findSprite(sprite); });
        makeLua();
        scriptsWritten = newestScript();
    }

    Preview::~Preview() {
        live.reset();
        (void)window.setActive(true);
        if (frameBuffer) glDeleteFramebuffers(1, &frameBuffer);
        if (colorTexture) glDeleteTextures(1, &colorTexture);
    }

    // ---- Lua ----

    void Preview::makeLua() {
        live.reset();
        engine::logging::resetOnce();
        live = std::make_unique<Live>();
        live->scripts = std::make_unique<engine::scripting::ScriptManager>();
        auto& lua = live->scripts->state();
        ui::lua_ui_bind(lua);
        ui::installUiRegistry(lua);
        // what the stand-ins have to say
        sol::table editor = lua.create_named_table("editor");
        editor.set_function("note", [this](const std::string& words) {
            noted.push_back(words);
            if (noted.size() > MostNotes) noted.erase(noted.begin());
        });
        live->stage = std::make_unique<graph::Stage>(look);
        live->stage->setLua(lua);
        // the stand-ins first: a controller may look a global up as it is read
        (void)runFile(lua, std::string(SampleFolder) + "/stubs.lua");
        // every controller, as the game reads them (DefinitionLoader::loadScreens)
        for (const auto& file : luaFiles(engine::utility::dataPath(ControllerFolder), false)) {
            const auto path = std::string(ControllerFolder) + "/" + file.filename().string();
            try {
                (void)live->scripts->load(path);
            } catch (const std::exception& error) {
                engine::logging::error("{}", error.what());
            }
        }
    }

    sol::object Preview::runSample(const std::string& view) {
        auto& lua = live->scripts->state();
        const auto path = std::string(SampleFolder) + "/" + view + ".lua";
        if (!std::filesystem::exists(engine::utility::dataPath(path))) return sol::make_object(lua, sol::lua_nil);
        return runFile(lua, path);
    }

    void Preview::hideAll() {
        if (!live) return;
        for (const auto& view : live->shown) live->stage->hide(view.id);
        live->shown.clear();
    }

    void Preview::showAll() {
        hideAll();
        if (!live || name.empty()) return;
        auto& lua = live->scripts->state();
        auto& stage = *live->stage;
        // fresh stand-ins, then the samples: those under it first, its own last (its changes to
        // the stand-ins win)
        (void)runFile(lua, std::string(SampleFolder) + "/stubs.lua");
        sol::object own = runSample(name);
        sampled = own.get_type() == sol::type::table;
        std::vector<std::pair<std::string, sol::object>> views;
        if (sampled) {
            const sol::optional<sol::table> beneath = own.as<sol::table>()["beneath"];
            if (beneath) {
                for (const auto& [key, value] : *beneath) {
                    if (value.get_type() == sol::type::string) views.emplace_back(value.as<std::string>(), sol::object{});
                }
            }
        }
        for (auto& [view, sample] : views) sample = runSample(view);
        if (!views.empty()) own = runSample(name);
        views.emplace_back(name, own);

        stage.useText(name, viewText);
        for (const auto& [view, sample] : views) {
            Live::Shown entry;
            entry.name = view;
            entry.id = stage.show(view);
            if (sample.get_type() == sol::type::table) {
                const sol::table table = sample.as<sol::table>();
                auto model = stage.model(entry.id);
                if (const sol::optional<sol::table> values = table["model"]; values && model.valid()) {
                    for (const auto& [key, value] : *values) model[key] = value;
                }
                if (const sol::optional<sol::protected_function> update = table["update"]) entry.update = *update;
            }
            live->shown.push_back(std::move(entry));
        }
    }

    void Preview::show(const std::string& view, std::string text) {
        if (live && !name.empty() && name != view) live->stage->useFile(name);
        name = view;
        viewText = std::move(text);
        controller = view;
        if (auto parsed = graph::parseView(viewText, view)) controller = parsed->controller;
        noted.clear();
        showAll();
    }

    void Preview::setText(std::string text) {
        viewText = std::move(text);
        if (auto parsed = graph::parseView(viewText, name)) controller = parsed->controller;
        // its views are made anew from it at the next pulse
        if (live) live->stage->useText(name, viewText);
    }

    void Preview::restart() {
        noted.clear();
        showAll();
    }

    void Preview::reloadScripts() {
        engine::logging::info("UI editor: Lua read again (stand-ins, controllers, samples)");
        makeLua();
        scriptsWritten = newestScript();
        noted.clear();
        showAll();
    }

    std::filesystem::file_time_type Preview::newestScript() const {
        std::filesystem::file_time_type newest{};
        std::error_code error;
        for (const char* folder : {ControllerFolder, SampleFolder}) {
            for (const auto& file : luaFiles(engine::utility::dataPath(folder), true)) {
                newest = std::max(newest, std::filesystem::last_write_time(file, error));
            }
        }
        return newest;
    }

    void Preview::pollScripts(const float seconds) {
        sinceScriptCheck += seconds;
        if (sinceScriptCheck < 1.f) return;
        sinceScriptCheck = 0.f;
        if (const auto newest = newestScript(); newest != scriptsWritten) {
            scriptsWritten = newest;
            reloadScripts();
        }
    }

    // ---- what is shown ----

    const graph::Node* Preview::root() const {
        if (!live || live->shown.empty()) return nullptr;
        return live->stage->root(live->shown.back().id);
    }

    sol::table Preview::model() const {
        if (!live || live->shown.empty()) return {};
        return live->stage->model(live->shown.back().id);
    }

    std::vector<std::string> Preview::controllerFunctions() const {
        std::vector<std::string> names;
        if (!live) return names;
        const sol::optional<sol::table> found = live->scripts->state()["ui"]["controllers"][controller];
        if (!found) return names;
        for (const auto& [key, value] : *found) {
            if (key.get_type() == sol::type::string && value.get_type() == sol::type::function) names.push_back(key.as<std::string>());
        }
        std::ranges::sort(names);
        return names;
    }

    std::filesystem::path Preview::controllerFile() const {
        return engine::utility::dataPath(ControllerFolder) / (controller + ".lua");
    }

    std::filesystem::path Preview::sampleFile() const { return engine::utility::dataPath(SampleFolder) / (name + ".lua"); }

    // ---- a frame ----

    void Preview::resize(const sf::Vector2u size) {
        if (size == textureSize || size.x == 0 || size.y == 0) return;
        textureSize = size;
        if (!colorTexture) glGenTextures(1, &colorTexture);
        glBindTexture(GL_TEXTURE_2D, colorTexture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(size.x), static_cast<GLsizei>(size.y), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                     nullptr);
        // pixel art: never smoothed when the editor scales it
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindTexture(GL_TEXTURE_2D, 0);
        if (!frameBuffer) glGenFramebuffers(1, &frameBuffer);
        glBindFramebuffer(GL_FRAMEBUFFER, frameBuffer);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTexture, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) engine::logging::error("UI editor: the preview's framebuffer is incomplete");
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    void Preview::frame(const float seconds, const sf::Vector2u size) {
        (void)window.setActive(true);
        resize(size);
        if (!live || textureSize.x == 0) return;
        auto& stage = *live->stage;
        const sf::Vector2f area(static_cast<float>(textureSize.x), static_cast<float>(textureSize.y));
        look.animate(seconds);
        // included views and the stylesheet saved since
        stage.poll(seconds);
        // the handlers the mouse asked for, then the models as a scene would write them
        stage.dispatch();
        for (auto& view : live->shown) {
            if (!view.update.valid()) continue;
            auto model = stage.model(view.id);
            if (!model.valid()) continue;
            if (auto result = view.update(model, seconds, area.x, area.y); !result.valid()) {
                const sol::error error = result;
                if (engine::logging::once("sample update " + view.name + error.what())) {
                    engine::logging::error("{}/{}.lua update: {}", SampleFolder, view.name, error.what());
                }
            }
        }

        nk_context* ctx = nuklear.context();
        const auto bounds = nk_rect(0.f, 0.f, area.x, area.y);
        nk_window_set_bounds(ctx, "Preview", bounds);
        if (nk_begin(ctx, "Preview", bounds, NK_WINDOW_NO_INPUT | NK_WINDOW_NO_SCROLLBAR | NK_WINDOW_BACKGROUND)) {
            nk_command_buffer* canvas = nk_window_get_canvas(ctx);
            nk_push_scissor(canvas, bounds);
            stage.pulse(seconds, area, canvas);
        }
        nk_end(ctx);

        glBindFramebuffer(GL_FRAMEBUFFER, frameBuffer);
        glViewport(0, 0, static_cast<GLsizei>(textureSize.x), static_cast<GLsizei>(textureSize.y));
        glDisable(GL_SCISSOR_TEST);
        // the game's sky is near its look's "background" behind its menus
        const auto back = look.theme().find("background").value_or(nk_color{0, 0, 0, 255});
        glClearColor(static_cast<float>(back.r) / 255.f, static_cast<float>(back.g) / 255.f, static_cast<float>(back.b) / 255.f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        nuklear.render(textureSize.x, textureSize.y);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    // ---- input ----

    void Preview::pointerMoved(const sf::Vector2f position) {
        if (live) live->stage->pointerMoved(position);
    }
    void Preview::pointerPressed(const sf::Vector2f position) {
        if (live) live->stage->pointerPressed(position);
    }
    void Preview::pointerReleased(const sf::Vector2f position) {
        if (live) live->stage->pointerReleased(position);
    }
    void Preview::pointerLeft() {
        if (live) live->stage->pointerLeft();
    }
    void Preview::wheel(const sf::Vector2f position, const float delta) {
        if (live) live->stage->wheel(position, delta);
    }
    void Preview::textEntered(const char32_t letter) {
        if (live) live->stage->textEntered(letter);
    }
    void Preview::keyPressed(const std::string_view key) {
        if (live) live->stage->keyPressed(key);
    }
    bool Preview::typing() const { return live && live->stage->typing(); }
}
