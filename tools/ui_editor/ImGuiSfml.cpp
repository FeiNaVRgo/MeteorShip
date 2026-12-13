#include "ui_editor/ImGuiSfml.h"

#include <algorithm>
#include <map>
#include <optional>
#include <string>

#include <SFML/Graphics/RenderWindow.hpp>
#include <SFML/Window/Clipboard.hpp>
#include <SFML/Window/Cursor.hpp>
#include <SFML/Window/Event.hpp>
#include <imgui.h>
#include <imgui_impl_opengl3.h>

namespace ms::ui_editor::imgui_sfml {
    namespace {
        using Key = sf::Keyboard::Key;

        ImGuiKey keyOf(const Key key) {
            if (key >= Key::A && key <= Key::Z) {
                return static_cast<ImGuiKey>(ImGuiKey_A + (static_cast<int>(key) - static_cast<int>(Key::A)));
            }
            if (key >= Key::Num0 && key <= Key::Num9) {
                return static_cast<ImGuiKey>(ImGuiKey_0 + (static_cast<int>(key) - static_cast<int>(Key::Num0)));
            }
            if (key >= Key::Numpad0 && key <= Key::Numpad9) {
                return static_cast<ImGuiKey>(ImGuiKey_Keypad0 + (static_cast<int>(key) - static_cast<int>(Key::Numpad0)));
            }
            if (key >= Key::F1 && key <= Key::F12) {
                return static_cast<ImGuiKey>(ImGuiKey_F1 + (static_cast<int>(key) - static_cast<int>(Key::F1)));
            }
            switch (key) {
                case Key::Escape: return ImGuiKey_Escape;
                case Key::LControl: return ImGuiKey_LeftCtrl;
                case Key::LShift: return ImGuiKey_LeftShift;
                case Key::LAlt: return ImGuiKey_LeftAlt;
                case Key::LSystem: return ImGuiKey_LeftSuper;
                case Key::RControl: return ImGuiKey_RightCtrl;
                case Key::RShift: return ImGuiKey_RightShift;
                case Key::RAlt: return ImGuiKey_RightAlt;
                case Key::RSystem: return ImGuiKey_RightSuper;
                case Key::Menu: return ImGuiKey_Menu;
                case Key::LBracket: return ImGuiKey_LeftBracket;
                case Key::RBracket: return ImGuiKey_RightBracket;
                case Key::Semicolon: return ImGuiKey_Semicolon;
                case Key::Comma: return ImGuiKey_Comma;
                case Key::Period: return ImGuiKey_Period;
                case Key::Apostrophe: return ImGuiKey_Apostrophe;
                case Key::Slash: return ImGuiKey_Slash;
                case Key::Backslash: return ImGuiKey_Backslash;
                case Key::Grave: return ImGuiKey_GraveAccent;
                case Key::Equal: return ImGuiKey_Equal;
                case Key::Hyphen: return ImGuiKey_Minus;
                case Key::Space: return ImGuiKey_Space;
                case Key::Enter: return ImGuiKey_Enter;
                case Key::Backspace: return ImGuiKey_Backspace;
                case Key::Tab: return ImGuiKey_Tab;
                case Key::PageUp: return ImGuiKey_PageUp;
                case Key::PageDown: return ImGuiKey_PageDown;
                case Key::End: return ImGuiKey_End;
                case Key::Home: return ImGuiKey_Home;
                case Key::Insert: return ImGuiKey_Insert;
                case Key::Delete: return ImGuiKey_Delete;
                case Key::Add: return ImGuiKey_KeypadAdd;
                case Key::Subtract: return ImGuiKey_KeypadSubtract;
                case Key::Multiply: return ImGuiKey_KeypadMultiply;
                case Key::Divide: return ImGuiKey_KeypadDivide;
                case Key::Left: return ImGuiKey_LeftArrow;
                case Key::Right: return ImGuiKey_RightArrow;
                case Key::Up: return ImGuiKey_UpArrow;
                case Key::Down: return ImGuiKey_DownArrow;
                case Key::Pause: return ImGuiKey_Pause;
                default: return ImGuiKey_None;
            }
        }

        void modifiers(ImGuiIO& io, const bool control, const bool shift, const bool alt, const bool system) {
            io.AddKeyEvent(ImGuiMod_Ctrl, control);
            io.AddKeyEvent(ImGuiMod_Shift, shift);
            io.AddKeyEvent(ImGuiMod_Alt, alt);
            io.AddKeyEvent(ImGuiMod_Super, system);
        }

        int buttonOf(const sf::Mouse::Button button) {
            switch (button) {
                case sf::Mouse::Button::Left: return 0;
                case sf::Mouse::Button::Right: return 1;
                case sf::Mouse::Button::Middle: return 2;
                default: return -1;
            }
        }

        std::optional<sf::Cursor::Type> cursorOf(const ImGuiMouseCursor cursor) {
            switch (cursor) {
                case ImGuiMouseCursor_Arrow: return sf::Cursor::Type::Arrow;
                case ImGuiMouseCursor_TextInput: return sf::Cursor::Type::Text;
                case ImGuiMouseCursor_ResizeAll: return sf::Cursor::Type::SizeAll;
                case ImGuiMouseCursor_ResizeNS: return sf::Cursor::Type::SizeVertical;
                case ImGuiMouseCursor_ResizeEW: return sf::Cursor::Type::SizeHorizontal;
                case ImGuiMouseCursor_ResizeNESW: return sf::Cursor::Type::SizeBottomLeftTopRight;
                case ImGuiMouseCursor_ResizeNWSE: return sf::Cursor::Type::SizeTopLeftBottomRight;
                case ImGuiMouseCursor_Hand: return sf::Cursor::Type::Hand;
                case ImGuiMouseCursor_NotAllowed: return sf::Cursor::Type::NotAllowed;
                default: return std::nullopt;
            }
        }

        struct State {
            std::map<ImGuiMouseCursor, sf::Cursor> cursors;
            ImGuiMouseCursor shown = ImGuiMouseCursor_COUNT;
            std::string clipboard;
        };

        State& state() {
            static State instance;
            return instance;
        }
    }

    void init(sf::RenderWindow& window) {
        (void)window.setActive(true);
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        auto& io = ImGui::GetIO();
        io.IniFilename = nullptr; // nothing written into the working folder
        io.BackendPlatformName = "meteorship_sfml";
        io.BackendFlags |= ImGuiBackendFlags_HasMouseCursors;
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

        auto& platform = ImGui::GetPlatformIO();
        platform.Platform_GetClipboardTextFn = [](ImGuiContext*) -> const char* {
            const auto utf8 = sf::Clipboard::getString().toUtf8();
            state().clipboard.assign(utf8.begin(), utf8.end());
            return state().clipboard.c_str();
        };
        platform.Platform_SetClipboardTextFn = [](ImGuiContext*, const char* text) {
            const std::string words(text ? text : "");
            sf::Clipboard::setString(sf::String::fromUtf8(words.begin(), words.end()));
        };

        ImFontConfig font;
        font.SizePixels = 16.f;
        io.Fonts->AddFontDefaultVector(&font);
        ImGui::GetStyle().FontSizeBase = 16.f;
        ImGui_ImplOpenGL3_Init(nullptr);
    }

    void shutdown() {
        ImGui_ImplOpenGL3_Shutdown();
        ImGui::DestroyContext();
        state().cursors.clear();
    }

    void handle(const sf::Event& event) {
        auto& io = ImGui::GetIO();
        if (const auto* moved = event.getIf<sf::Event::MouseMoved>()) {
            io.AddMousePosEvent(static_cast<float>(moved->position.x), static_cast<float>(moved->position.y));
        } else if (const auto* pressed = event.getIf<sf::Event::MouseButtonPressed>()) {
            if (const int button = buttonOf(pressed->button); button >= 0) io.AddMouseButtonEvent(button, true);
        } else if (const auto* released = event.getIf<sf::Event::MouseButtonReleased>()) {
            if (const int button = buttonOf(released->button); button >= 0) io.AddMouseButtonEvent(button, false);
        } else if (const auto* wheel = event.getIf<sf::Event::MouseWheelScrolled>()) {
            if (wheel->wheel == sf::Mouse::Wheel::Vertical) io.AddMouseWheelEvent(0.f, wheel->delta);
            else io.AddMouseWheelEvent(wheel->delta, 0.f);
        } else if (event.is<sf::Event::MouseLeft>()) {
            io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
        } else if (const auto* typed = event.getIf<sf::Event::TextEntered>()) {
            // control characters come as keys
            if (typed->unicode >= 32 && typed->unicode != 127) io.AddInputCharacter(typed->unicode);
        } else if (const auto* down = event.getIf<sf::Event::KeyPressed>()) {
            modifiers(io, down->control, down->shift, down->alt, down->system);
            if (const auto key = keyOf(down->code); key != ImGuiKey_None) io.AddKeyEvent(key, true);
        } else if (const auto* up = event.getIf<sf::Event::KeyReleased>()) {
            modifiers(io, up->control, up->shift, up->alt, up->system);
            if (const auto key = keyOf(up->code); key != ImGuiKey_None) io.AddKeyEvent(key, false);
        } else if (event.is<sf::Event::FocusGained>()) {
            io.AddFocusEvent(true);
        } else if (event.is<sf::Event::FocusLost>()) {
            io.AddFocusEvent(false);
        }
    }

    void newFrame(sf::RenderWindow& window, const float seconds) {
        auto& io = ImGui::GetIO();
        const auto size = window.getSize();
        io.DisplaySize = ImVec2(static_cast<float>(size.x), static_cast<float>(size.y));
        io.DisplayFramebufferScale = ImVec2(1.f, 1.f);
        io.DeltaTime = std::max(seconds, 1e-4f);

        // the mouse's shape, as ImGui wants it
        const auto wanted = ImGui::GetMouseCursor();
        if (wanted != state().shown && !(io.ConfigFlags & ImGuiConfigFlags_NoMouseCursorChange)) {
            state().shown = wanted;
            if (wanted == ImGuiMouseCursor_None) {
                window.setMouseCursorVisible(false);
            } else {
                window.setMouseCursorVisible(true);
                const auto type = cursorOf(wanted).value_or(sf::Cursor::Type::Arrow);
                auto found = state().cursors.find(wanted);
                if (found == state().cursors.end()) {
                    if (auto made = sf::Cursor::createFromSystem(type)) found = state().cursors.emplace(wanted, std::move(*made)).first;
                }
                if (found != state().cursors.end()) window.setMouseCursor(found->second);
            }
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui::NewFrame();
    }

    void render() {
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    }
}
