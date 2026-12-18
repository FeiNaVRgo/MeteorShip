#include "game/Saves/Profiles.h"

#include <chrono>
#include <exception>
#include <format>
#include <stdexcept>
#include <system_error>
#include <utility>

#include <boost/json.hpp>

#include "engine/Files/FileIO.h"
#include "engine/Core/Log.h"
#include "engine/Saves/SaveFile.h"
#include "game/Saves/Migrations.h"
#include "game/Saves/Unlocks.h"

namespace ms::saves {
    namespace {
        const std::optional<ProfileData> NoProfile;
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
            profile = engine::saves::readFile<ProfileData>(folderOf(index) / "profile.json", profileFormat(), backups);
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
        // nothing left in it (its file was set aside as unreadable): just gone
        if (std::filesystem::is_empty(folder, error)) {
            std::filesystem::remove(folder, error);
            return;
        }
        // moved aside rather than removed, so a slip of the mouse can be undone by hand
        const auto stamp = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
        const auto kept = backups / std::format("{}-{:%Y%m%d-%H%M%S}", folder.filename().string(), stamp);
        if (!backups.empty()) {
            std::filesystem::create_directories(backups, error);
            std::filesystem::rename(folder, kept, error);
            if (!error) {
                engine::log::info("Save file {} moved to {}", index + 1, kept.string());
                return;
            }
        }
        // no backups folder (or another drive): remove it
        std::filesystem::remove_all(folder, error);
        if (error) engine::log::error("Could not delete {}: {}", folder.string(), error.message());
    }

    bool Profiles::save(const int index) {
        const auto* profile = get(index);
        if (!profile || root.empty()) return false;
        return engine::saves::writeFile(folderOf(index) / "profile.json", profileFormat(), *profile).has_value();
    }

    std::optional<RunSave> Profiles::loadRun(const int index, const int slot) const {
        if (!validIndex(index) || !validSlot(slot) || root.empty()) return std::nullopt;
        return engine::saves::readFile<RunSave>(runFile(index, slot), runFormat(), backups);
    }

    bool Profiles::saveRun(const int index, const int slot, const RunSave& run) {
        auto* profile = get(index);
        if (!profile || !validSlot(slot) || root.empty()) return false;
        if (!engine::saves::writeFile(runFile(index, slot), runFormat(), run, false)) return false;
        profile->slots[static_cast<std::size_t>(slot)] = run.summary;
        profile->lastPlayed = run.summary.savedAt;
        return save(index);
    }

    bool Profiles::unlock(const int index, const std::string_view kind, const std::string_view id) {
        auto* profile = get(index);
        if (!profile || !saves::unlock(*profile, kind, id)) return false;
        engine::log::info("Save file {} unlocked {} '{}'", index + 1, kind, id);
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
