#include "engine/Assets/EngineFiles.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace ms::engine::assets {
    std::optional<std::string> engineFile(const std::string_view name) {
        const auto files = builtInFiles();
        const auto found = std::ranges::find(files, name, &EngineFile::name);
        if (found == files.end()) return std::nullopt;
#ifdef METEORSHIP_ENGINE_SOURCE_DIR
        // the source folder's copy, for hot reload while working on the engine
        if (std::ifstream file(std::filesystem::path(METEORSHIP_ENGINE_SOURCE_DIR) / name, std::ios::binary); file) {
            return std::string(std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{});
        }
#endif
        return std::string(found->text);
    }
}
