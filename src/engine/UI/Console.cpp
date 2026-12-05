#include "engine/UI/Console.h"

#include <algorithm>
#include <cstring>
#include <format>

#include <sol/sol.hpp>

#include "engine/UI/Nk.h"
#include "engine/Utility/Log.h"
#include "engine/nuklear_config.h"

namespace ms::engine::ui {
    void Console::toggle() {
        openFlag = !openFlag;
        focusInput = openFlag;
        seenErrors = logging::errorCount();
    }

    void Console::drawErrorBadge(nk_context* ctx, const sf::Vector2u windowSize) const {
        const auto errors = logging::errorCount();
        if (errors <= seenErrors) return;
        const auto text = std::format("{} new error{} - F12 to see", errors - seenErrors,
                                      errors - seenErrors == 1 ? "" : "s");
        const Panel<place::TopCenter> badge{
            .name = "ErrorBadge", .size = {220.f, 30.f}, .placement = {.gap = 8.f},
            .style = {.background = nk_rgba(120, 20, 20, 200), .flags = NK_WINDOW_NO_INPUT | NK_WINDOW_NO_SCROLLBAR}};
        badge.draw(ctx, windowSize, [&] {
            nk_layout_row_dynamic(ctx, 16.f, 1);
            nk_label_colored(ctx, text.c_str(), NK_TEXT_CENTERED, nk_rgb(255, 230, 230));
        });
    }

    void Console::run(sol::state& lua, std::string command) {
        // drop the newline or control characters the text box may have kept
        std::erase_if(command, [](const char c) { return static_cast<unsigned char>(c) < 32; });
        if (command.empty()) return;
        logging::info("> {}", command);
        if (history.empty() || history.back() != command) history.push_back(command);
        historyCursor = history.size();

        // compile it as an expression first so "game.world.ecs:alive_count()" prints
        // its value; only if that doesn't parse is it run as a statement (run once either way)
        sol::load_result chunk = lua.load("return " + command, "=console");
        if (!chunk.valid()) chunk = lua.load(command, "=console");
        if (!chunk.valid()) {
            const sol::error error = chunk;
            logging::error("{}", error.what());
            return;
        }
        sol::protected_function function = chunk;
        const auto result = function();
        if (!result.valid()) {
            const sol::error error = result;
            logging::error("{}", error.what());
            return;
        }
        if (result.return_count() > 0) {
            const sol::object value = result.get<sol::object>();
            if (value.get_type() != sol::type::lua_nil && value.get_type() != sol::type::none) {
                const sol::protected_function tostring = lua["tostring"];
                const auto text = tostring(value);
                if (text.valid()) logging::info("= {}", text.get<std::string>());
            }
        }
    }

    void Console::draw(nk_context* ctx, const sf::Vector2u windowSize, sol::state& lua) {
        if (!openFlag) {
            drawErrorBadge(ctx, windowSize);
            return;
        }
        seenErrors = logging::errorCount();
        constexpr auto name = "Console";
        constexpr float lineHeight = 16.f;
        constexpr float inputHeight = 28.f;
        const float width = static_cast<float>(windowSize.x) - 24.f;
        const float height = std::max(160.f, static_cast<float>(windowSize.y) * 0.45f);

        // up/down walk through earlier commands
        const auto recall = [this] {
            const auto& entry = history[historyCursor];
            inputLength = static_cast<int>(std::min(entry.size(), input.size() - 1));
            std::memcpy(input.data(), entry.data(), static_cast<std::size_t>(inputLength));
        };
        if (!history.empty() && nk_input_is_key_pressed(&ctx->input, NK_KEY_UP) && historyCursor > 0) {
            --historyCursor;
            recall();
        } else if (!history.empty() && nk_input_is_key_pressed(&ctx->input, NK_KEY_DOWN) &&
                   historyCursor < history.size()) {
            ++historyCursor;
            if (historyCursor == history.size()) inputLength = 0;
            else recall();
        }

        // stays above the scene's own windows so clicks and keys land here
        const Panel<place::At, focus::Always> panel{
            .name = name, .size = {width, height}, .placement = {.position = {12.f, 12.f}},
            .style = {.background = nk_rgba(8, 10, 14, 230), .flags = NK_WINDOW_BORDER | NK_WINDOW_NO_SCROLLBAR}};
        panel.draw(ctx, windowSize, [&] {
            // as many of the newest log lines as fit above the input line
            const auto lines = logging::recentLines();
            const auto rows = static_cast<std::size_t>(
                std::max(1.f, (height - inputHeight - 24.f) / (lineHeight + ctx->style.window.spacing.y)));
            const std::size_t first = lines.size() > rows ? lines.size() - rows : 0;
            nk_layout_row_dynamic(ctx, lineHeight, 1);
            for (std::size_t i = 0; i < rows; ++i) {
                const std::size_t index = first + i;
                if (index >= lines.size()) {
                    nk_spacing(ctx, 1);
                    continue;
                }
                const auto& line = lines[index];
                const struct nk_color color =
                    line.level == logging::Level::Error ? nk_rgb(255, 110, 100)
                    : line.level == logging::Level::Warn ? nk_rgb(240, 200, 90)
                    : nk_rgb(200, 205, 215);
                nk_label_colored(ctx, line.text.c_str(), NK_TEXT_LEFT, color);
            }

            nk_layout_row_dynamic(ctx, inputHeight, 1);
            if (focusInput) {
                nk_edit_focus(ctx, NK_EDIT_FIELD);
                focusInput = false;
            }
            const auto flags = nk_edit_string(ctx, NK_EDIT_FIELD | NK_EDIT_SIG_ENTER, input.data(),
                                              &inputLength, static_cast<int>(input.size()) - 1,
                                              nk_filter_default);
            if (flags & NK_EDIT_COMMITED) {
                std::string command(input.data(), static_cast<std::size_t>(inputLength));
                inputLength = 0;
                focusInput = true; // keep typing after Enter
                run(lua, std::move(command));
            }
        });
    }
}
