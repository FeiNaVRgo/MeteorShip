#ifndef METEORSHIP_STEAM_H
#define METEORSHIP_STEAM_H

// Steam, when the game runs with it: achievements, stats, rich presence, the overlay.
//
// Nothing of Steam is needed to build. The Steamworks library (libsteam_api.so,
// steam_api64.dll or libsteam_api.dylib, from the SDK's redistributable_bin) is loaded when
// the game starts, from next to the executable or else from the library path, and used
// through its flat C API. Without the library, without a running Steam client, or when
// Steam can't start for any other reason (logged), available() is false and every call
// does nothing, so one build runs with Steam and without it. STEAM.md says how to ship it.
//
// Start it before the window opens: on Windows the overlay hooks the graphics API when
// Steam starts.

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>

namespace ms::engine::platform {
    class Steam {
    public:
        struct Options {
            // the game's Steam app id; 0 while developing (Steam then reads it from a
            // steam_appid.txt in the working directory)
            std::uint32_t appId = 0;
            // where to look for the library first (the executable's folder)
            std::filesystem::path folder;
            // false: Steam isn't even looked for
            bool enabled = true;
            // an environment variable that, set to anything but "" or "0", does the same as
            // enabled = false (MeteorShip: METEORSHIP_NO_STEAM); "" for none
            std::string offVariable;
        };

        // For a release build that has an app id: true when the game wasn't started by
        // Steam, which now starts it again itself, so this process should quit at once.
        // False without the library or without an app id.
        [[nodiscard]] static bool restartThroughSteam(const Options& options);

        Steam();
        ~Steam(); // stores what changed and shuts Steam down
        Steam(const Steam&) = delete;
        Steam& operator=(const Steam&) = delete;

        // Loads the library and starts Steam; false (logged) when it can't, and then
        // everything below does nothing.
        bool start(const Options& options);
        void shutdown();
        // Once a frame: Steam's callbacks (the overlay opening, the user's stats arriving),
        // achievements waiting for those stats, and the stats stored when something changed.
        void update(float seconds);

        [[nodiscard]] bool available() const { return running; }
        // why it isn't available, or who it runs as
        [[nodiscard]] const std::string& status() const { return statusText; }
        [[nodiscard]] const std::string& userName() const { return user; }
        [[nodiscard]] std::uint32_t appId() const { return app; }
        // the Steam overlay (Shift+Tab) is open: the game should pause
        [[nodiscard]] bool overlayOpen() const { return overlay; }

        // ---- achievements, by their API names on the Steamworks site ----
        // Unlocks it (once Steam has the user's stats, so maybe a moment later); true when
        // Steam runs.
        bool unlockAchievement(std::string_view name);
        // whether the user has it (or it is waiting to be unlocked)
        [[nodiscard]] bool hasAchievement(std::string_view name);
        // takes it away again, for testing achievements
        bool clearAchievement(std::string_view name);
        // Steam's "3 / 10" notice for an achievement that counts up
        bool showProgress(std::string_view name, int current, int most);

        // ---- stats, whole numbers, by their API names ----
        bool setStat(std::string_view name, int value);
        [[nodiscard]] std::optional<int> getStat(std::string_view name);

        // ---- rich presence: what friends see; "status" shows in the friends list ----
        bool setPresence(std::string_view key, std::string_view value);
        void clearPresence();

        // writes changed stats and achievements to Steam now (update does it every few seconds)
        void storeStats();

    private:
        struct Api;
        std::unique_ptr<Api> api;
        bool running = false;
        bool overlay = false;
        bool statsReady = false;
        bool dirty = false;      // stats or achievements changed since they were last stored
        float sinceStore = 0.f;
        float sinceRetry = 0.f;
        std::uint32_t app = 0;
        std::string user;
        std::string statusText = "not started";
        std::set<std::string, std::less<>> pending;  // achievements waiting for the user's stats
        std::set<std::string, std::less<>> achieved; // known to be unlocked

        void dispatchCallbacks();
        void unlockPending();
    };
}

#endif //METEORSHIP_STEAM_H
