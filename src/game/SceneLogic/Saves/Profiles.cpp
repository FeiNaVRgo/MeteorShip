#include "game/SceneLogic/Saves/Profiles.h"

#include <chrono>
#include <exception>
#include <format>
#include <stdexcept>
#include <system_error>
#include <utility>

#include <boost/json.hpp>

#include "engine/Utility/FileIO.h"
#include "engine/Utility/Log.h"
#include "engine/Utility/SaveState/Serialization.h"
#include "game/SceneLogic/Saves/Unlocks.h"

namespace ms::scene_logic::saves {
    namespace savestate = engine::utility::savestate;

    namespace {
        const std::optional<ProfileData> NoProfile;

        // `T` read from the file; nullopt when there is no file, or (logged) it is broken
        template<typename T>
        std::optional<T> readFile(const std::filesystem::path& path, const std::string_view what) {
            const auto text = engine::utility::tryReadTextFile(path);
            if (!text) return std::nullopt;
            try {
                T value{};
                savestate::detail::from_json_into(boost::json::parse(*text), value);
                return value;
            } catch (const std::exception& error) {
                engine::logging::error("Could not read {} {}: {}", what, path.string(), error.what());
                return std::nullopt;
            }
        }

        bool writeFile(const std::filesystem::path& path, const boost::json::value& value, const bool pretty) {
            std::error_code ignore;
            std::filesystem::create_directories(path.parent_path(), ignore);
            std::string text;
            if (pretty) {
                savestate::detail::pretty_print(text, value);
                text.push_back('\n');
            } else {
                text = boost::json::serialize(value);
            }
            if (const auto error = engine::utility::writeTextFileAtomic(path, text)) {
                engine::logging::error("Could not save: {}", *error);
                return false;
            }
            return true;
        }
    }

    std::string nowText() {
        const auto now = std::chrono::floor<std::chrono::minutes>(std::chrono::system_clock::now());
        try {
            return std::format("{:%Y-%m-%d %H:%M}", std::chrono::zoned_time{std::chrono::current_zone(), now}.get_local_time());
        } catch (const std::exception&) {
            return std::format("{:%Y-%m-%d %H:%M} UTC", now);
        }
    }

    std::filesystem::path Profiles::folderOf(const int index) const {
        return root / ("profile_" + std::to_string(index + 1));
    }

    std::filesystem::path Profiles::runFile(const int index, const int slot) const {
        return folderOf(index) / ("run_" + std::to_string(slot + 1) + ".json");
    }

    void Profiles::load() {
        for (int index = 0; index < ProfileCount; ++index) {
            auto& profile = profiles[static_cast<std::size_t>(index)];
            profile.reset();
            if (root.empty()) continue;
            profile = readFile<ProfileData>(folderOf(index) / "profile.json", "save file");
            // one slot per run slot, whatever the file had
            if (profile) profile->slots.resize(SlotCount);
        }
        if (selectedIndex >= 0 && !profiles[static_cast<std::size_t>(selectedIndex)]) selectedIndex = -1;
    }

    const std::optional<ProfileData>& Profiles::at(const int index) const {
        return validIndex(index) ? profiles[static_cast<std::size_t>(index)] : NoProfile;
    }

    ProfileData* Profiles::get(const int index) {
        if (!validIndex(index)) return nullptr;
        auto& profile = profiles[static_cast<std::size_t>(index)];
        return profile ? &*profile : nullptr;
    }

    ProfileData& Profiles::create(const int index, std::string name) {
        if (!validIndex(index)) throw std::out_of_range("Profiles::create: no save file place " + std::to_string(index));
        // whatever was there (a save file that couldn't be read) is kept in backups
        erase(index);
        auto& profile = profiles[static_cast<std::size_t>(index)];
        profile.emplace();
        profile->name = name.empty() ? "Save " + std::to_string(index + 1) : std::move(name);
        profile->created = profile->lastPlayed = nowText();
        (void)save(index);
        return *profile;
    }

    void Profiles::erase(const int index) {
        if (!validIndex(index)) return;
        profiles[static_cast<std::size_t>(index)].reset();
        if (selectedIndex == index) selectedIndex = -1;
        const auto folder = folderOf(index);
        std::error_code error;
        if (root.empty() || !std::filesystem::exists(folder, error)) return;
        // moved aside rather than removed, so a slip of the mouse can be undone by hand
        const auto stamp = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
        const auto kept = backups / std::format("{}-{:%Y%m%d-%H%M%S}", folder.filename().string(), stamp);
        if (!backups.empty()) {
            std::filesystem::create_directories(backups, error);
            std::filesystem::rename(folder, kept, error);
            if (!error) {
                engine::logging::info("Save file {} moved to {}", index + 1, kept.string());
                return;
            }
        }
        // no backups folder (or another drive): remove it
        std::filesystem::remove_all(folder, error);
        if (error) engine::logging::error("Could not delete {}: {}", folder.string(), error.message());
    }

    bool Profiles::save(const int index) {
        const auto* profile = get(index);
        if (!profile || root.empty()) return false;
        return writeFile(folderOf(index) / "profile.json", savestate::encode(*profile), true);
    }

    std::optional<RunSave> Profiles::loadRun(const int index, const int slot) const {
        if (!validIndex(index) || !validSlot(slot) || root.empty()) return std::nullopt;
        return readFile<RunSave>(runFile(index, slot), "run");
    }

    bool Profiles::saveRun(const int index, const int slot, const RunSave& run) {
        auto* profile = get(index);
        if (!profile || !validSlot(slot) || root.empty()) return false;
        if (!writeFile(runFile(index, slot), savestate::encode(run), false)) return false;
        profile->slots[static_cast<std::size_t>(slot)] = run.summary;
        profile->lastPlayed = run.summary.savedAt;
        return save(index);
    }

    bool Profiles::unlock(const int index, const std::string_view kind, const std::string_view id) {
        auto* profile = get(index);
        if (!profile || !saves::unlock(*profile, kind, id)) return false;
        engine::logging::info("Save file {} unlocked {} '{}'", index + 1, kind, id);
        news.push_back({.profile = index, .kind = std::string(kind), .id = std::string(id)});
        (void)save(index);
        return true;
    }

    void Profiles::eraseRun(const int index, const int slot) {
        auto* profile = get(index);
        if (!profile || !validSlot(slot)) return;
        profile->slots[static_cast<std::size_t>(slot)].reset();
        std::error_code ignore;
        if (!root.empty()) std::filesystem::remove(runFile(index, slot), ignore);
        (void)save(index);
    }
}
