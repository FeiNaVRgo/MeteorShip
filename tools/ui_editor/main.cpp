// MeteorShipUiEditor: the views (assets/screens/*.xml) edited with a live preview drawn by
// the game's own UI code (UI_SCREENS.md, The UI editor).
//
//   MeteorShipUiEditor [view]     opens that view first (else main_menu)

#include <exception>
#include <string>

#include <SFML/Graphics/RenderWindow.hpp>

#include "engine/Graphics/OpenGl.h"
#include "engine/Utility/DataPath.h"
#include "engine/Utility/Log.h"
#include "ui_editor/Editor.h"
#include "ui_editor/ImGuiSfml.h"

int main(const int argc, char** argv) {
    using namespace ms;
    // the source folder (METEORSHIP_DATA_DIR): the files the editor changes are the ones in git
    engine::utility::initDataRoot();
    try {
        sf::RenderWindow window(sf::VideoMode({1680, 960}), "MeteorShip UI editor", sf::Style::Default, sf::State::Windowed,
                                sf::ContextSettings{0, 0, 0, 3, 3});
        window.setVerticalSyncEnabled(true);
        const auto gl = engine::graphics::loadOpenGl(window);
        engine::logging::info("UI editor: OpenGL {} on {}", gl.version, gl.renderer);
        ui_editor::imgui_sfml::init(window);
        {
            ui_editor::Editor editor(window, argc > 1 ? std::string(argv[1]) : std::string{});
            editor.run();
        }
        ui_editor::imgui_sfml::shutdown();
    } catch (const std::exception& error) {
        engine::logging::error("UI editor: {}", error.what());
        return 1;
    }
    return 0;
}
