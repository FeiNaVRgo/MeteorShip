#include "engine/Files/DataPath.h"

#include <algorithm>

#include <stdexcept>
#include <string>
#include <system_error>

#if defined(_WIN32)
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
#endif

namespace ms::engine::files {
    std::filesystem::path executableFolder() {
#if defined(_WIN32)
        std::wstring buffer(MAX_PATH, L'\0');
        while (true) {
            const DWORD length = GetModuleFileNameW(nullptr, buffer.data(),
                                                    static_cast<DWORD>(buffer.size()));
            if (length == 0) return {};
            if (length < buffer.size()) {
                buffer.resize(length);
                break;
            }
            buffer.resize(buffer.size() * 2); // the path was cut off, try a bigger buffer
        }
        return std::filesystem::path(buffer).parent_path();
#else
        std::error_code error;
        const auto exe = std::filesystem::read_symlink("/proc/self/exe", error);
        return error ? std::filesystem::path{} : exe.parent_path();
#endif
    }

    namespace {
        std::filesystem::path root;

        bool looksLikeDataFolder(const std::filesystem::path& folder, const std::vector<std::string>& markers) {
            if (folder.empty()) return false;
            std::error_code error;
            return std::ranges::all_of(markers, [&](const std::string& marker) {
                return std::filesystem::is_directory(folder / marker, error);
            });
        }

        std::string_view withoutDotSlash(std::string_view relative) {
            while (relative.starts_with("./") || relative.starts_with(".\\")) relative.remove_prefix(2);
            return relative;
        }
    }

    void initDataRoot(const std::vector<std::string>& markers) {
#ifdef METEORSHIP_DATA_DIR
        if (const std::filesystem::path source(METEORSHIP_DATA_DIR); looksLikeDataFolder(source, markers)) {
            root = source;
            return;
        }
#endif
        if (const auto exe = executableFolder(); looksLikeDataFolder(exe, markers)) {
            root = exe;
            return;
        }
        std::error_code error;
        root = std::filesystem::current_path(error);
    }

    const std::filesystem::path& dataRoot() {
        return root;
    }

    std::filesystem::path dataPath(const std::string_view relative) {
        const std::filesystem::path path(withoutDotSlash(relative));
        if (path.is_absolute()) return path;
        return (root / path).lexically_normal();
    }

    std::filesystem::path modDataPath(const std::string_view relative) {
        const std::filesystem::path path(withoutDotSlash(relative));
        if (path.empty() || path.is_absolute() || path.has_root_name() || path.has_root_directory()) {
            throw std::runtime_error("'" + std::string(relative) + "' must be a path inside the game folder");
        }
        for (const auto& part : path.lexically_normal()) {
            if (part == "..") {
                throw std::runtime_error("'" + std::string(relative) + "' must not leave the game folder");
            }
        }
        return (root / path).lexically_normal();
    }

    std::string normalizedDataKey(const std::string_view relative) {
        return std::filesystem::path(withoutDotSlash(relative)).lexically_normal().generic_string();
    }
}
