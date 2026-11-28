#ifndef METEORSHIP_CONSOLE_H
#define METEORSHIP_CONSOLE_H

// On-screen console, toggled with F12: shows the recent log lines (errors in red)
// and runs Lua typed into its input line, in the game's Lua state.

#include <array>
#include <string>
#include <vector>

#include <SFML/System/Vector2.hpp>

struct nk_context;

namespace sol {
    class state;
}

namespace ms::ui {
    class Console {
        static inline bool openFlag = false;
        std::array<char, 256> input{};
        int inputLength = 0;
        bool focusInput = false;
        std::vector<std::string> history;
        std::size_t historyCursor = 0;

        void run(sol::state& lua, std::string command);

    public:
        // true while the console is open; game input (steering, firing, Escape) ignores
        // the keyboard and mouse meanwhile
        static bool isOpen() { return openFlag; }
        void toggle();

        // call every frame between nk_input_end and rendering; draws nothing when closed
        void draw(nk_context* ctx, sf::Vector2u windowSize, sol::state& lua);
    };
}

#endif //METEORSHIP_CONSOLE_H
