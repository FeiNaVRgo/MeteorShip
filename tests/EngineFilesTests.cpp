#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>

#include "TestFramework.h"
#include "engine/Assets/EngineFiles.h"

namespace assets = ms::engine::assets;

namespace {
    std::string readFile(const std::filesystem::path& path) {
        std::ifstream file(path, std::ios::binary);
        return {std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
    }

    // a folder of its own under the system's temp folder, removed when it goes
    struct TempFolder {
        std::filesystem::path path =
            std::filesystem::temp_directory_path() / ("ms_engine_files_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        TempFolder() { std::filesystem::create_directories(path); }
        ~TempFolder() {
            std::error_code error;
            std::filesystem::remove_all(path, error);
        }
    };
}

TEST(engine_files_are_built_in_whole) {
    const std::set<std::string_view> expected{
        "Graphics/shaders/bloom_down.frag", "Graphics/shaders/bloom_up.frag", "Graphics/shaders/composite.frag",
        "Graphics/shaders/light.frag",      "Graphics/shaders/normal_encode.frag", "Physics/detect_collision.cl"};
    std::set<std::string_view> names;
    for (const auto& file : assets::builtInFiles()) {
        CHECK(names.insert(file.name).second); // each once
        CHECK(!file.text.empty());
        CHECK(file.text.find('\0') == std::string_view::npos); // the closing 0 isn't part of it
#ifdef METEORSHIP_DATA_DIR
        // byte for byte the file in src/engine
        CHECK(file.text == readFile(std::filesystem::path(METEORSHIP_DATA_DIR) / "src/engine" / file.name));
#endif
    }
    CHECK(names == expected);
}

TEST(engine_files_prefer_the_source_folder) {
    const TempFolder folder;
    std::filesystem::create_directories(folder.path / "Graphics/shaders");
    std::ofstream(folder.path / "Graphics/shaders/composite.frag", std::ios::binary) << "edited";
    // a file that isn't built in stays unknown, even when the folder has it
    std::ofstream(folder.path / "Graphics/shaders/extra.frag", std::ios::binary) << "extra";

    assets::setEngineSourceFolder(folder.path);
    CHECK(assets::engineFile("Graphics/shaders/composite.frag") == std::optional<std::string>("edited"));
    // missing from the folder: the built-in copy
    const auto bloom = assets::engineFile("Graphics/shaders/bloom_up.frag");
    CHECK(bloom && !bloom->empty() && *bloom != "edited");
    CHECK(!assets::engineFile("Graphics/shaders/extra.frag"));

    assets::setEngineSourceFolder({});
    CHECK(assets::engineSourceFolder().empty());
    const auto composite = assets::engineFile("Graphics/shaders/composite.frag");
    CHECK(composite && *composite != "edited");
    CHECK(!assets::engineFile("Graphics/shaders/none.frag"));
}
