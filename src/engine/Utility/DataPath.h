#ifndef METEORSHIP_DATAPATH_H
#define METEORSHIP_DATAPATH_H

// Where the game's own files (assets, scripts, BTreeXML) live, so nothing depends on
// the working directory the game happened to be started from.

#include <filesystem>
#include <string_view>

namespace ms::engine::utility {
    // Finds the data folder. Call once at startup, before anything loads a file.
    // Order: the source folder for dev builds (METEORSHIP_DATA_DIR, see CMakeLists),
    // then the folder the executable is in, then the working directory.
    void initDataRoot();

    [[nodiscard]] const std::filesystem::path& dataRoot();

    // the folder the running executable is in; empty when it can't be found
    [[nodiscard]] std::filesystem::path executableFolder();

    // dataRoot() / relative. A leading "./" is ignored; an absolute path is returned as is.
    [[nodiscard]] std::filesystem::path dataPath(std::string_view relative);

    // For paths that come from mods and scripts: they must be relative and stay inside
    // the data folder (no "..", no drive letters). Throws std::runtime_error otherwise.
    [[nodiscard]] std::filesystem::path modDataPath(std::string_view relative);

    // The same path written the same way every time ("./scripts\\a.lua" -> "scripts/a.lua"),
    // for use as a cache key. Doesn't touch the disk.
    [[nodiscard]] std::string normalizedDataKey(std::string_view relative);
}

#endif //METEORSHIP_DATAPATH_H
