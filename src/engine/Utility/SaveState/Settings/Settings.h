#ifndef METEORSHIP_SETTINGS_H
#define METEORSHIP_SETTINGS_H

#include <filesystem>
#include <expected>
#include <string>
#include <utility>

#include "engine/Utility/SaveState/Settings/SettingsData.h"
#include "engine/Utility/Log.h"
#include "engine/Utility/SaveState/SaveState.h"

namespace ms::engine::utility
{
    class Settings
    {
        SettingsData data_;
        savestate::SaveState st_;
        std::filesystem::path path_;

        static constexpr const char* kKey = "settings";

    public:
        explicit Settings(std::filesystem::path path = "settings.json")
            : path_(std::move(path)) {
            if (auto r = st_.bind(kKey, data_); !r) logging::warn("Settings: {}", r.error());
            if (std::filesystem::exists(path_)) {
                if (auto r = st_.load_from_file(path_); !r) {
                    logging::warn("Settings: {} (using defaults where load failed)", r.error());
                }
            }
        }

        Settings(const Settings&) = delete;
        Settings& operator=(const Settings&) = delete;
        Settings(Settings&&) = delete;
        Settings& operator=(Settings&&) = delete;

        ~Settings() {
            if (auto r = save(); !r) logging::warn("Settings: {}", r.error());
        }

        SettingsData*       operator->()       { return &data_; }
        const SettingsData* operator->() const { return &data_; }

        std::expected<void, savestate::Error> save() const {
            return st_.save_to_file(path_);
        }
    };
}

#endif //METEORSHIP_SETTINGS_H