#include "game/UI/ScreenLibrary.h"

#include <exception>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>

#include "engine/Utility/DataPath.h"
#include "engine/Utility/Log.h"

namespace ms::ui {
    namespace {
        constexpr float CheckEvery = 0.5f;

        bool validName(const std::string_view name) {
            if (name.empty()) return false;
            for (const char c : name) {
                if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) return false;
            }
            return true;
        }

        std::filesystem::file_time_type writtenAt(const std::filesystem::path& file) {
            std::error_code error;
            const auto time = std::filesystem::last_write_time(file, error);
            return error ? std::filesystem::file_time_type{} : time;
        }
    }

    ScreenLibrary::ScreenLibrary(std::string folder) : folder(std::move(folder)) {}

    bool ScreenLibrary::read(const std::string& name, Entry& entry) {
        const auto shown = folder + "/" + name + ".xml";
        entry.written = writtenAt(entry.file);
        std::ifstream in(entry.file, std::ios::binary);
        if (!in) {
            engine::logging::error("UI screen '{}': no file {}", name, shown);
            return false;
        }
        const std::string xml{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        auto screen = layout::parse(xml, name);
        if (!screen) {
            engine::logging::error("UI screen {}: {}{}", shown, screen.error(),
                                   entry.screen ? " (the last version that worked stays)" : "");
            return false;
        }
        for (const auto& warning : screen->warnings) engine::logging::warn("UI screen {}: {}", shown, warning);
        if (entry.screen) engine::logging::info("UI screen {} read again", shown);
        entry.screen = std::move(*screen);
        ++changes;
        return true;
    }

    const layout::Screen* ScreenLibrary::find(const std::string_view name) {
        auto found = entries.find(name);
        if (found == entries.end()) {
            Entry entry;
            if (validName(name)) {
                try {
                    entry.file = engine::utility::modDataPath(folder + "/" + std::string(name) + ".xml");
                } catch (const std::exception& error) {
                    engine::logging::error("UI screen '{}': {}", name, error.what());
                }
            } else {
                engine::logging::error("UI screen '{}': a screen's name is letters, digits and _", name);
            }
            found = entries.emplace(std::string(name), std::move(entry)).first;
            if (!found->second.file.empty()) (void)read(found->first, found->second);
        }
        return found->second.screen ? &*found->second.screen : nullptr;
    }

    void ScreenLibrary::poll(const float seconds) {
        sinceCheck += seconds;
        if (sinceCheck < CheckEvery) return;
        sinceCheck = 0.f;
        for (auto& [name, entry] : entries) {
            if (entry.file.empty()) continue;
            // a broken save is read once; the next save is read again
            if (const auto written = writtenAt(entry.file); written != entry.written) (void)read(name, entry);
        }
    }

    void ScreenLibrary::reloadAll() {
        for (auto& [name, entry] : entries) {
            if (!entry.file.empty()) (void)read(name, entry);
        }
    }
}
