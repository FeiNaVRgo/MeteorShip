#ifndef METEORSHIP_SCREENLIBRARY_H
#define METEORSHIP_SCREENLIBRARY_H

// The screens' layouts, read from assets/screens/<name>.xml the first time each is drawn and
// read again whenever the file is saved (checked twice a second) or on F5. A file that
// is missing or broken is logged, and the last version that worked stays on screen.

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "game/UI/Layout.h"

namespace ms::ui {
    class ScreenLibrary {
        struct Entry {
            std::filesystem::path file;
            std::filesystem::file_time_type written{}; // when the version read was saved
            std::optional<layout::Screen> screen;      // the last version that worked
        };

        std::string folder;
        std::map<std::string, Entry, std::less<>> entries;
        float sinceCheck = 0.f;
        std::uint64_t changes = 0;

        // reads the file again; false (logged) when it can't be used
        bool read(const std::string& name, Entry& entry);

    public:
        // `folder` relative to the data folder
        explicit ScreenLibrary(std::string folder = "assets/screens");

        // The layout of screen `name`, read on first use; nullptr when there has never
        // been a version that works.
        const layout::Screen* find(std::string_view name);
        // every half second of `seconds` added up: the files saved since are read again
        void poll(float seconds);
        // F5: every file read again
        void reloadAll();
        // goes up whenever a layout is read (again)
        [[nodiscard]] std::uint64_t version() const { return changes; }
    };
}

#endif //METEORSHIP_SCREENLIBRARY_H
