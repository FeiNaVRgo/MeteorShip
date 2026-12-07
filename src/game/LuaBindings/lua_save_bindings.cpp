// lua_save_bind: see lua_save_bindings.h
#include "game/LuaBindings/lua_save_bindings.h"
#include "engine/LuaBindings/sol_optional_compat.h"

#include <stdexcept>
#include <string>
#include <vector>

#include <sol/sol.hpp>

#include "game/SceneLogic/Saves/Profiles.h"
#include "game/SceneLogic/Saves/Unlocks.h"
#include "game/Scripting/UnlockRegistry.h"
#include "game/Scripting/Unlocks.h"

namespace ms::scripting {
    namespace {
        void checkKind(const std::string& kind, const char* what) {
            if (!scene_logic::saves::isKnownKind(kind)) {
                throw std::runtime_error(std::string(what) + ": the kind must be \"pilot\", \"turret\" or \"spell\", not \"" +
                                         kind + "\"");
            }
        }
    }

    void lua_save_bind(sol::state& lua) {
        installUnlockRegistry(lua);

        lua.new_usertype<SaveFileRef>("SaveFile", sol::no_constructor,
            "name", sol::readonly_property([](const SaveFileRef& save) { return save.get().name; }),
            "best_score", sol::readonly_property([](const SaveFileRef& save) { return save.get().bestScore; }),
            "best_wave", sol::readonly_property([](const SaveFileRef& save) { return save.get().bestWave; }),
            "runs_started", sol::readonly_property([](const SaveFileRef& save) { return save.get().runsStarted; }),
            "runs_lost", sol::readonly_property([](const SaveFileRef& save) { return save.get().runsLost; }),
            "play_time", sol::readonly_property([](const SaveFileRef& save) { return save.get().playTime; }),
            // save:counter(name) -> how many so far ("kills.scout", "kills", "waves_cleared"...; 0 for none)
            "counter", [](const SaveFileRef& save, const std::string& name) {
                const auto& counters = save.get().counters;
                const auto found = counters.find(name);
                return found == counters.end() ? 0 : found->second;
            },
            // save:add(name [, amount]) -> the counter after adding (1 by default); kept with the save file
            "add", [](const SaveFileRef& save, const std::string& name, const sol::optional<int> amount) {
                return save.get().counters[name] += amount.value_or(1);
            },
            // save:unlock(kind, id) -> true when it was locked until now (and is announced)
            "unlock", [](const SaveFileRef& save, const std::string& kind, const std::string& id) {
                checkKind(kind, "save:unlock");
                return save.profiles->unlock(save.index, kind, id);
            },
            "has_unlocked", [](const SaveFileRef& save, const std::string& kind, const std::string& id) {
                checkKind(kind, "save:has_unlocked");
                return scene_logic::saves::hasUnlocked(save.get(), kind, id);
            },
            // whether the player has ever had it in this save file
            "has_found", [](const SaveFileRef& save, const std::string& kind, const std::string& id) {
                checkKind(kind, "save:has_found");
                return scene_logic::saves::hasFound(save.get(), kind, id);
            });
    }
}
