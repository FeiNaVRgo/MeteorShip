#include "engine/Platform/Steam.h"

#include <array>
#include <cstdlib>
#include <cstring>
#include <format>
#include <vector>

#include "engine/Core/Log.h"

#if defined(_WIN32)
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
#else
    #include <dlfcn.h>
#endif

// The Steamworks flat API (steam_api_flat.h), declared here instead of including the SDK:
// plain C functions taking the interface as their first argument. Accessors carry their
// interface's version in their name (SteamAPI_SteamUserStats_v012), which changes between
// SDK releases, so every version is tried.

namespace ms::engine::platform {
    namespace {
#if defined(_WIN32)
        constexpr const char* LibraryName = "steam_api64.dll";
        void* openLibrary(const std::filesystem::path& path) { return reinterpret_cast<void*>(LoadLibraryW(path.wstring().c_str())); }
        void* symbolIn(void* library, const char* name) {
            return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(library), name));
        }
        void closeLibrary(void* library) { FreeLibrary(static_cast<HMODULE>(library)); }
#else
    #if defined(__APPLE__)
        constexpr const char* LibraryName = "libsteam_api.dylib";
    #else
        constexpr const char* LibraryName = "libsteam_api.so";
    #endif
        void* openLibrary(const std::filesystem::path& path) { return dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL); }
        void* symbolIn(void* library, const char* name) { return dlsym(library, name); }
        void closeLibrary(void* library) { dlclose(library); }
#endif

        // a callback as manual dispatch hands it over (CallbackMsg_t)
        struct CallbackMsg {
            std::int32_t user;
            std::int32_t id;
            std::uint8_t* param;
            std::int32_t size;
        };

        // callback ids: k_iSteamFriendsCallbacks + 31, k_iSteamUserStatsCallbacks + 1 / + 2
        constexpr std::int32_t GameOverlayActivated = 331;
        constexpr std::int32_t UserStatsReceived = 1101;
        constexpr std::int32_t UserStatsStored = 1102;
        constexpr std::int32_t ResultOk = 1; // EResult k_EResultOK

        // what the library is called next to the executable first, then on the library path
        void* loadLibrary(const std::filesystem::path& folder) {
            if (!folder.empty()) {
                if (void* library = openLibrary(folder / LibraryName)) return library;
            }
            return openLibrary(LibraryName);
        }

        bool disabledByEnvironment(const Steam::Options& options) {
            if (options.offVariable.empty()) return false;
            const char* value = std::getenv(options.offVariable.c_str());
            return value && *value && std::strcmp(value, "0") != 0;
        }
    }

    struct Steam::Api {
        void* library = nullptr;

        template<typename F>
        F find(const char* name) const {
            return reinterpret_cast<F>(symbolIn(library, name));
        }

        // `SteamAPI_<interface>_v<NNN>` for the newest version the library has
        void* accessor(const std::string_view interfaceName) const {
            for (int version = 40; version >= 1; --version) {
                const auto name = std::format("SteamAPI_{}_v{:03}", interfaceName, version);
                if (const auto get = find<void* (*)()>(name.c_str())) return get();
            }
            return nullptr;
        }

        // starting and stopping
        std::int32_t (*initFlat)(char* error) = nullptr;                                   // ESteamAPIInitResult, 0 = OK
        std::int32_t (*initInternal)(const char* versions, char* error) = nullptr;
        bool (*initOld)() = nullptr;
        void (*shutdown)() = nullptr;
        // callbacks
        void (*dispatchInit)() = nullptr;
        std::int32_t (*steamPipe)() = nullptr;
        void (*runFrame)(std::int32_t pipe) = nullptr;
        bool (*nextCallback)(std::int32_t pipe, CallbackMsg* message) = nullptr;
        void (*freeCallback)(std::int32_t pipe) = nullptr;
        std::int32_t pipe = 0;
        // ISteamUserStats
        void* stats = nullptr;
        bool (*setAchievement)(void*, const char*) = nullptr;
        bool (*getAchievement)(void*, const char*, bool*) = nullptr;
        bool (*clearAchievement)(void*, const char*) = nullptr;
        bool (*progress)(void*, const char*, std::uint32_t, std::uint32_t) = nullptr;
        bool (*setStat)(void*, const char*, std::int32_t) = nullptr;
        bool (*getStat)(void*, const char*, std::int32_t*) = nullptr;
        bool (*storeStats)(void*) = nullptr;
        bool (*requestStats)(void*) = nullptr; // older SDKs only; newer ones ask at start
        // ISteamFriends
        void* friends = nullptr;
        bool (*setPresence)(void*, const char*, const char*) = nullptr;
        void (*clearPresence)(void*) = nullptr;
        const char* (*personaName)(void*) = nullptr;
        // ISteamUtils
        void* utils = nullptr;
        std::uint32_t (*appId)(void*) = nullptr;

        ~Api() {
            if (library) closeLibrary(library);
        }
    };

    bool Steam::restartThroughSteam(const Options& options) {
        if (!options.enabled || options.appId == 0 || disabledByEnvironment(options)) return false;
        void* library = loadLibrary(options.folder);
        if (!library) return false;
        bool restart = false;
        if (const auto check = reinterpret_cast<bool (*)(std::uint32_t)>(symbolIn(library, "SteamAPI_RestartAppIfNecessary"))) {
            restart = check(options.appId);
        }
        closeLibrary(library);
        return restart;
    }

    Steam::Steam() = default;

    Steam::~Steam() { shutdown(); }

    bool Steam::start(const Options& options) {
        shutdown();
        if (!options.enabled || disabledByEnvironment(options)) {
            statusText = "off";
            engine::log::info("Steam: off");
            return false;
        }
        auto loaded = std::make_unique<Api>();
        loaded->library = loadLibrary(options.folder);
        if (!loaded->library) {
            statusText = std::format("no {} found", LibraryName);
            engine::log::info("Steam: not used ({})", statusText);
            return false;
        }
        auto& a = *loaded;
        a.initFlat = a.find<decltype(a.initFlat)>("SteamAPI_InitFlat");
        a.initInternal = a.find<decltype(a.initInternal)>("SteamInternal_SteamAPI_Init");
        a.initOld = a.find<decltype(a.initOld)>("SteamAPI_Init");
        a.shutdown = a.find<decltype(a.shutdown)>("SteamAPI_Shutdown");
        a.dispatchInit = a.find<decltype(a.dispatchInit)>("SteamAPI_ManualDispatch_Init");
        a.steamPipe = a.find<decltype(a.steamPipe)>("SteamAPI_GetHSteamPipe");
        a.runFrame = a.find<decltype(a.runFrame)>("SteamAPI_ManualDispatch_RunFrame");
        a.nextCallback = a.find<decltype(a.nextCallback)>("SteamAPI_ManualDispatch_GetNextCallback");
        a.freeCallback = a.find<decltype(a.freeCallback)>("SteamAPI_ManualDispatch_FreeLastCallback");
        if (!(a.initFlat || a.initInternal || a.initOld) || !a.shutdown || !a.dispatchInit || !a.steamPipe || !a.runFrame ||
            !a.nextCallback || !a.freeCallback) {
            statusText = std::format("{} is too old or not Steam's", LibraryName);
            engine::log::warn("Steam: not used ({})", statusText);
            return false;
        }

        // SteamErrMsg is 1024 characters
        std::array<char, 1024> error{};
        bool started = false;
        if (a.initFlat) {
            started = a.initFlat(error.data()) == 0;
        } else if (a.initInternal) {
            started = a.initInternal(nullptr, error.data()) == 0;
        } else {
            started = a.initOld();
        }
        if (!started) {
            statusText = error[0] ? std::string(error.data()) : std::string("Steam isn't running, or doesn't know this game");
            engine::log::info("Steam: not used ({})", statusText);
            return false;
        }

        a.dispatchInit();
        a.pipe = a.steamPipe();
        a.stats = a.accessor("SteamUserStats");
        a.friends = a.accessor("SteamFriends");
        a.utils = a.accessor("SteamUtils");
        a.setAchievement = a.find<decltype(a.setAchievement)>("SteamAPI_ISteamUserStats_SetAchievement");
        a.getAchievement = a.find<decltype(a.getAchievement)>("SteamAPI_ISteamUserStats_GetAchievement");
        a.clearAchievement = a.find<decltype(a.clearAchievement)>("SteamAPI_ISteamUserStats_ClearAchievement");
        a.progress = a.find<decltype(a.progress)>("SteamAPI_ISteamUserStats_IndicateAchievementProgress");
        a.setStat = a.find<decltype(a.setStat)>("SteamAPI_ISteamUserStats_SetStatInt32");
        a.getStat = a.find<decltype(a.getStat)>("SteamAPI_ISteamUserStats_GetStatInt32");
        a.storeStats = a.find<decltype(a.storeStats)>("SteamAPI_ISteamUserStats_StoreStats");
        a.requestStats = a.find<decltype(a.requestStats)>("SteamAPI_ISteamUserStats_RequestCurrentStats");
        a.setPresence = a.find<decltype(a.setPresence)>("SteamAPI_ISteamFriends_SetRichPresence");
        a.clearPresence = a.find<decltype(a.clearPresence)>("SteamAPI_ISteamFriends_ClearRichPresence");
        a.personaName = a.find<decltype(a.personaName)>("SteamAPI_ISteamFriends_GetPersonaName");
        a.appId = a.find<decltype(a.appId)>("SteamAPI_ISteamUtils_GetAppID");

        api = std::move(loaded);
        running = true;
        overlay = statsReady = dirty = false;
        sinceStore = sinceRetry = 0.f;
        user = api->friends && api->personaName ? std::string(api->personaName(api->friends)) : std::string();
        app = api->utils && api->appId ? api->appId(api->utils) : options.appId;
        if (api->stats && api->requestStats) (void)api->requestStats(api->stats);
        statusText = std::format("running as {} (app {})", user.empty() ? "?" : user, app);
        engine::log::info("Steam: {}", statusText);
        return true;
    }

    void Steam::shutdown() {
        if (running) {
            storeStats();
            api->shutdown();
            engine::log::info("Steam: shut down");
        }
        running = false;
        overlay = false;
        statsReady = false;
        api.reset();
        pending.clear();
        achieved.clear();
    }

    void Steam::update(const float seconds) {
        if (!running) return;
        dispatchCallbacks();
        sinceRetry += seconds;
        sinceStore += seconds;
        // stats may come late (or their callback not at all): keep trying now and then
        constexpr float RetryEvery = 1.f;
        if (!pending.empty() && (statsReady || sinceRetry >= RetryEvery)) {
            sinceRetry = 0.f;
            unlockPending();
        }
        constexpr float StoreEvery = 3.f;
        if (dirty && sinceStore >= StoreEvery) storeStats();
    }

    void Steam::dispatchCallbacks() {
        api->runFrame(api->pipe);
        CallbackMsg message{};
        while (api->nextCallback(api->pipe, &message)) {
            // the structs start with what is read here, whatever their packing
            if (message.id == GameOverlayActivated && message.param && message.size >= 1) {
                overlay = message.param[0] != 0;
            } else if (message.id == UserStatsReceived && message.param && message.size >= 12) {
                std::uint64_t game = 0;
                std::int32_t result = 0;
                std::memcpy(&game, message.param, sizeof game);
                std::memcpy(&result, message.param + 8, sizeof result);
                // the game id's low 24 bits are the app id
                if ((game & 0xFFFFFFu) == app || app == 0) {
                    statsReady = result == ResultOk;
                    if (!statsReady) engine::log::warn("Steam: the user's stats didn't arrive (result {})", result);
                }
            } else if (message.id == UserStatsStored && message.param && message.size >= 12) {
                std::int32_t result = 0;
                std::memcpy(&result, message.param + 8, sizeof result);
                if (result != ResultOk) engine::log::warn("Steam: storing stats failed (result {})", result);
            }
            api->freeCallback(api->pipe);
        }
    }

    void Steam::unlockPending() {
        for (auto it = pending.begin(); it != pending.end();) {
            if (api->stats && api->setAchievement && api->setAchievement(api->stats, it->c_str())) {
                engine::log::info("Steam: achievement {} unlocked", *it);
                achieved.insert(*it);
                dirty = true;
                it = pending.erase(it);
            } else {
                ++it;
            }
        }
    }

    bool Steam::unlockAchievement(const std::string_view name) {
        if (!running || name.empty()) return false;
        if (achieved.contains(name)) return true;
        pending.emplace(name);
        unlockPending();
        return true;
    }

    bool Steam::hasAchievement(const std::string_view name) {
        if (!running) return false;
        if (achieved.contains(name) || pending.contains(name)) return true;
        bool has = false;
        const std::string key(name);
        if (api->stats && api->getAchievement && api->getAchievement(api->stats, key.c_str(), &has) && has) achieved.insert(key);
        return has;
    }

    bool Steam::clearAchievement(const std::string_view name) {
        if (!running || !api->stats || !api->clearAchievement) return false;
        const std::string key(name);
        achieved.erase(key);
        pending.erase(key);
        const bool cleared = api->clearAchievement(api->stats, key.c_str());
        dirty = dirty || cleared;
        return cleared;
    }

    bool Steam::showProgress(const std::string_view name, const int current, const int most) {
        if (!running || !api->stats || !api->progress || current < 0 || most <= 0 || current >= most) return false;
        const std::string key(name);
        return api->progress(api->stats, key.c_str(), static_cast<std::uint32_t>(current), static_cast<std::uint32_t>(most));
    }

    bool Steam::setStat(const std::string_view name, const int value) {
        if (!running || !api->stats || !api->setStat) return false;
        const std::string key(name);
        const bool set = api->setStat(api->stats, key.c_str(), value);
        dirty = dirty || set;
        return set;
    }

    std::optional<int> Steam::getStat(const std::string_view name) {
        if (!running || !api->stats || !api->getStat) return std::nullopt;
        const std::string key(name);
        std::int32_t value = 0;
        if (!api->getStat(api->stats, key.c_str(), &value)) return std::nullopt;
        return value;
    }

    bool Steam::setPresence(const std::string_view key, const std::string_view value) {
        if (!running || !api->friends || !api->setPresence) return false;
        const std::string k(key);
        const std::string v(value);
        return api->setPresence(api->friends, k.c_str(), v.c_str());
    }

    void Steam::clearPresence() {
        if (running && api->friends && api->clearPresence) api->clearPresence(api->friends);
    }

    void Steam::storeStats() {
        if (!running || !dirty) return;
        sinceStore = 0.f;
        if (api->stats && api->storeStats && api->storeStats(api->stats)) dirty = false;
    }
}
