#include "game/Saves/Migrations.h"

namespace ms::saves {
    const engine::saves::Format& settingsFormat() {
        static const engine::saves::Format format{
            .what = "settings",
            .version = 1,
            .migrations = {
                // version 0 (before versions): {"settings": {...}} instead of {"data": {...}}
                {.from = 0, .apply = [](boost::json::object& file) {
                     if (const auto found = file.find("settings"); found != file.end()) {
                         // taken out before "data" goes in, which may move the object's entries
                         boost::json::value settings = std::move(found->value());
                         file.erase(found);
                         file["data"] = std::move(settings);
                     }
                 }},
            },
        };
        return format;
    }

    const engine::saves::Format& profileFormat() {
        // version 1 files (the profile's fields at the top) are set aside: none migrates
        static const engine::saves::Format format{.what = "save file", .version = 2, .migrations = {}};
        return format;
    }

    const engine::saves::Format& runFormat() {
        // Set aside, since none migrates: version 1 files (the run's fields at the top) and
        // version 2 (the ship, the shop and the rest as fields of their own)
        static const engine::saves::Format format{.what = "run", .version = 3, .migrations = {}};
        return format;
    }
}
