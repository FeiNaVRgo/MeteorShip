#ifndef METEORSHIP_SAVEFILE_H
#define METEORSHIP_SAVEFILE_H

// One value (a reflected struct) in one file, with a version, so a later build can still
// read a file an earlier one wrote:
//
//   { "version": 2, "data": { ...the value, field by field (Serialization.h)... } }
//
// Each kind of file has a Format: its current version and the migrations that bring an
// older file up to it, one version at a time. A file without "version" is version 0.
//
//   const saves::Format ProfileFormat{.what = "save file", .version = 2, .migrations = {
//       // {.from = 1, .apply = [](boost::json::object& file) { /* rename, move, fill in */ }},
//   }};
//   std::optional<ProfileData> profile = saves::readFile<ProfileData>(path, ProfileFormat, backups);
//   saves::writeFile(path, ProfileFormat, *profile);
//
// A file that can't be brought to the current version (older with no migration for it,
// newer than this build, or broken) is moved into the backups folder, logged, and read as
// missing; nothing is ever deleted. A field the file leaves out keeps its default, so
// adding a field needs no migration. Writes are atomic: a crash never leaves half a file.
//
// For a value kept for the whole run (the settings), File<T> holds it with its file.

#include <chrono>
#include <expected>
#include <filesystem>
#include <format>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <boost/json.hpp>

#include "engine/Core/Log.h"
#include "engine/Files/FileIO.h"
#include "engine/Saves/Serialization.h"

namespace ms::engine::saves {
    // turns a file of version `from` into one of version from + 1 (the whole file: its
    // "version" is set by the caller, its "data" is what changes)
    struct Migration {
        int from = 0;
        std::function<void(boost::json::object& file)> apply;
    };

    struct Format {
        std::string what = "file"; // for the log: "save file", "settings"
        int version = 1;
        std::vector<Migration> migrations;
    };

    namespace detail {
        // Moves the file into `backups` (removes it when there is no backups folder), as
        // <folder>_<name>-<when>.<ext>, so files of the same name don't collide.
        inline void setAside(const std::filesystem::path& path, const std::filesystem::path& backups, const std::string& what) {
            std::error_code error;
            if (!backups.empty()) {
                const auto stamp = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
                const auto kept = backups / std::format("{}_{}-{:%Y%m%d-%H%M%S}{}", path.parent_path().filename().string(),
                                                        path.stem().string(), stamp, path.extension().string());
                std::filesystem::create_directories(backups, error);
                std::filesystem::rename(path, kept, error);
                if (!error) {
                    log::warn("The {} {} was moved to {}", what, path.string(), kept.string());
                    return;
                }
            }
            std::filesystem::remove(path, error);
            log::warn("The {} {} was removed", what, path.string());
        }

        // the file's JSON brought up to the format's version; the error says why it can't be
        inline std::expected<boost::json::object, std::string> upgrade(boost::json::value parsed, const Format& format) {
            if (!parsed.is_object()) return std::unexpected("it isn't a JSON object");
            auto& file = parsed.as_object();
            int version = 0;
            if (const auto* stored = file.if_contains("version")) {
                if (!stored->is_int64()) return std::unexpected("its \"version\" isn't a whole number");
                version = static_cast<int>(stored->as_int64());
            }
            if (version > format.version) {
                return std::unexpected(std::format("it is version {}, newer than this build reads ({})", version, format.version));
            }
            while (version < format.version) {
                const auto step = std::ranges::find(format.migrations, version, &Migration::from);
                if (step == format.migrations.end() || !step->apply) {
                    return std::unexpected(std::format("it is version {} and nothing brings it to {}", version, format.version));
                }
                step->apply(file);
                file["version"] = ++version;
            }
            return std::move(file);
        }
    }

    // The value in the file: nullopt when there is none, or when it can't be read (then it
    // is moved into `backups`, see the top of this file).
    template<typename T>
    std::optional<T> readFile(const std::filesystem::path& path, const Format& format, const std::filesystem::path& backups) {
        const auto text = files::tryReadTextFile(path);
        if (!text) return std::nullopt;
        std::string problem;
        try {
            boost::system::error_code parseError;
            auto parsed = boost::json::parse(*text, parseError);
            if (parseError) {
                problem = "it isn't JSON: " + parseError.message();
            } else if (auto file = detail::upgrade(std::move(parsed), format)) {
                T value{};
                if (const auto* data = file->if_contains("data")) decode_into(*data, value);
                return value;
            } else {
                problem = file.error();
            }
        } catch (const std::exception& error) {
            problem = error.what();
        }
        log::error("Could not read the {} {}: {}", format.what, path.string(), problem);
        detail::setAside(path, backups, format.what);
        return std::nullopt;
    }

    // Writes the value with the format's version, atomically; the error is logged too.
    template<typename T>
    std::expected<void, Error> writeFile(const std::filesystem::path& path, const Format& format, const T& value,
                                         const bool pretty = true) {
        boost::json::object file;
        file["version"] = format.version;
        file["data"] = encode(value);
        std::error_code ignore;
        std::filesystem::create_directories(path.parent_path(), ignore);
        if (auto error = files::writeTextFileAtomic(path, to_text(file, pretty))) {
            log::error("Could not save the {}: {}", format.what, *error);
            return std::unexpected(std::move(*error));
        }
        return {};
    }

    // A value kept for the whole run with its file (the settings): read when made (its
    // defaults when there is no file), written by save().
    template<typename T>
    class File {
        std::filesystem::path path_;
        std::filesystem::path backups_;
        Format format_;
        T value_{};

    public:
        File(std::filesystem::path path, Format format, std::filesystem::path backups)
            : path_(std::move(path)), backups_(std::move(backups)), format_(std::move(format)) {
            if (auto read = readFile<T>(path_, format_, backups_)) value_ = std::move(*read);
        }

        File(const File&) = delete;
        File& operator=(const File&) = delete;

        T& get() { return value_; }
        [[nodiscard]] const T& get() const { return value_; }
        T* operator->() { return &value_; }
        const T* operator->() const { return &value_; }

        std::expected<void, Error> save() const { return writeFile(path_, format_, value_); }
        [[nodiscard]] const std::filesystem::path& path() const { return path_; }
    };
}

#endif //METEORSHIP_SAVEFILE_H
