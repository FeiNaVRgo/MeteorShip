#ifndef METEORSHIP_LOG_H
#define METEORSHIP_LOG_H

// Small logger: every line goes to stderr and to the log file opened with
// logging::open (normally <save dir>/logs/game.log). The windowed MinGW build has
// no console, so the file is the only place errors show up.

#include <chrono>
#include <deque>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace ms::engine::logging {
    enum class Level { Info, Warn, Error };

    struct Line {
        Level level;
        std::string text;
    };

    namespace detail {
        // how many recent lines are kept in memory for the on-screen console
        inline constexpr std::size_t RecentLineCount = 200;

        struct State {
            std::mutex mutex;
            std::ofstream file;
            std::deque<Line> recent;
            std::size_t errorCount = 0;
            std::unordered_set<std::string> onceKeys;
        };

        inline State& state() {
            static State instance;
            return instance;
        }

        constexpr std::string_view levelName(const Level level) {
            switch (level) {
                case Level::Info: return "info";
                case Level::Warn: return "warn";
                case Level::Error: return "error";
            }
            return "?";
        }

        inline void write(const Level level, const std::string_view message) {
            auto& s = state();
            const std::lock_guard lock(s.mutex);
            const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
            std::string line = std::format("[{:%Y-%m-%d %H:%M:%S}] [{}] {}", now, levelName(level), message);
            std::cerr << line << '\n';
            if (s.file.is_open()) {
                s.file << line << '\n';
                s.file.flush();
            }
            if (level == Level::Error) ++s.errorCount;
            s.recent.push_back({level, std::move(line)});
            while (s.recent.size() > RecentLineCount) s.recent.pop_front();
        }
    }

    // Opens (and truncates) the log file. Safe to call once at startup; lines logged
    // before it only go to stderr and the in-memory buffer.
    inline void open(const std::filesystem::path& path) {
        auto& s = detail::state();
        {
            const std::lock_guard lock(s.mutex);
            std::error_code ec;
            if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
            s.file.open(path, std::ios::out | std::ios::trunc);
        }
        if (!s.file.is_open()) {
            detail::write(Level::Warn, "could not open log file " + path.string());
        }
    }

    // A copy of the most recent lines, oldest first.
    inline std::vector<Line> recentLines() {
        auto& s = detail::state();
        const std::lock_guard lock(s.mutex);
        return {s.recent.begin(), s.recent.end()};
    }

    // Number of errors logged since startup.
    inline std::size_t errorCount() {
        auto& s = detail::state();
        const std::lock_guard lock(s.mutex);
        return s.errorCount;
    }

    // True the first time a key is seen, so something that fails every tick logs one
    // message instead of flooding the log:  if (logging::once(key)) logging::warn(...);
    inline bool once(const std::string_view key) {
        auto& s = detail::state();
        const std::lock_guard lock(s.mutex);
        return s.onceKeys.emplace(key).second;
    }

    // every once() key counts as new again (F5 reloads the scripts and calls this)
    inline void resetOnce() {
        auto& s = detail::state();
        const std::lock_guard lock(s.mutex);
        s.onceKeys.clear();
    }

    template<Level L, typename... Args>
    void write(std::format_string<Args...> format, Args&&... args) {
        detail::write(L, std::format(format, std::forward<Args>(args)...));
    }

    template<typename... Args>
    void info(std::format_string<Args...> format, Args&&... args) {
        write<Level::Info>(format, std::forward<Args>(args)...);
    }

    template<typename... Args>
    void warn(std::format_string<Args...> format, Args&&... args) {
        write<Level::Warn>(format, std::forward<Args>(args)...);
    }

    template<typename... Args>
    void error(std::format_string<Args...> format, Args&&... args) {
        write<Level::Error>(format, std::forward<Args>(args)...);
    }

    // write<L>(...) once per key
    template<Level L, typename... Args>
    void writeOnce(const std::string_view key, std::format_string<Args...> format, Args&&... args) {
        if (once(key)) write<L>(format, std::forward<Args>(args)...);
    }
}

#endif //METEORSHIP_LOG_H
