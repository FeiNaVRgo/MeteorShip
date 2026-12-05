#ifndef METEORSHIP_FILEIO_H
#define METEORSHIP_FILEIO_H

// Reading and writing whole files, the one way every loader and saver does it.
// (Parsing them as JSON is in Utility/Json.h.)

#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

namespace ms::engine::utility {
    // the whole file, or nothing when it can't be opened
    [[nodiscard]] inline std::optional<std::string> tryReadTextFile(const std::filesystem::path& path) {
        std::ifstream file(path, std::ios::binary);
        if (!file) return std::nullopt;
        std::ostringstream contents;
        contents << file.rdbuf();
        return std::move(contents).str();
    }

    // the whole file; throws "Failed to open <what>: <path>" when it can't be opened
    [[nodiscard]] inline std::string readTextFile(const std::filesystem::path& path, const std::string_view what) {
        auto contents = tryReadTextFile(path);
        if (!contents) throw std::runtime_error("Failed to open " + std::string(what) + ": " + path.string());
        return std::move(*contents);
    }

    // writes the whole file; false when it can't be opened
    inline bool writeTextFile(const std::filesystem::path& path, const std::string_view contents) {
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        if (!file) return false;
        file.write(contents.data(), static_cast<std::streamsize>(contents.size()));
        file.flush();
        return static_cast<bool>(file);
    }

    // Writes next to the file first and then renames it over the old one, so a crash
    // halfway leaves the previous version intact. Returns an error message on failure.
    [[nodiscard]] inline std::optional<std::string> writeTextFileAtomic(const std::filesystem::path& path,
                                                                        const std::string_view contents) {
        std::filesystem::path temporary = path;
        temporary += ".tmp";
        std::error_code ignore;
        if (!writeTextFile(temporary, contents)) {
            std::filesystem::remove(temporary, ignore);
            return "Failed to write " + temporary.string();
        }
        std::error_code error;
        std::filesystem::rename(temporary, path, error);
        if (error) {
            std::filesystem::remove(temporary, ignore);
            return "Failed to replace " + path.string() + ": " + error.message();
        }
        return std::nullopt;
    }
}

#endif //METEORSHIP_FILEIO_H
