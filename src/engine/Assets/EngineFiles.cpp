#include "engine/Assets/EngineFiles.h"

#include <algorithm>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <utility>

// GCC takes #embed as C++26; clang (and so clangd in an IDE) still calls it an extension
#if defined(__clang__)
#pragma clang diagnostic ignored "-Wc23-extensions"
#endif

namespace ms::engine::assets {
    namespace {
        // Each file's bytes, built in by #embed and ended by a 0. The compiler lists every
        // embedded file as a dependency, so editing one rebuilds just this file. A new
        // file needs its array here and its line in builtInFiles() below.
        constexpr char bloomDown[] = {
#embed "../Graphics/shaders/bloom_down.frag" suffix(,)
            0};
        constexpr char bloomUp[] = {
#embed "../Graphics/shaders/bloom_up.frag" suffix(,)
            0};
        constexpr char composite[] = {
#embed "../Graphics/shaders/composite.frag" suffix(,)
            0};
        constexpr char light[] = {
#embed "../Graphics/shaders/light.frag" suffix(,)
            0};
        constexpr char normalEncode[] = {
#embed "../Graphics/shaders/normal_encode.frag" suffix(,)
            0};
        constexpr char collisionKernel[] = {
#embed "../Physics/detect_collision.cl" suffix(,)
            0};

        // the text of one of the arrays above, without its closing 0
        template<std::size_t N>
        constexpr std::string_view text(const char (&bytes)[N]) {
            return {bytes, N - 1};
        }

        std::filesystem::path sourceFolder;
    }

    std::span<const EngineFile> builtInFiles() {
        static constexpr EngineFile files[] = {
            {"Graphics/shaders/bloom_down.frag", text(bloomDown)},
            {"Graphics/shaders/bloom_up.frag", text(bloomUp)},
            {"Graphics/shaders/composite.frag", text(composite)},
            {"Graphics/shaders/light.frag", text(light)},
            {"Graphics/shaders/normal_encode.frag", text(normalEncode)},
            {"Physics/detect_collision.cl", text(collisionKernel)},
        };
        return files;
    }

    void setEngineSourceFolder(std::filesystem::path folder) { sourceFolder = std::move(folder); }

    const std::filesystem::path& engineSourceFolder() { return sourceFolder; }

    std::optional<std::string> engineFile(const std::string_view name) {
        const auto files = builtInFiles();
        const auto found = std::ranges::find(files, name, &EngineFile::name);
        if (found == files.end()) return std::nullopt;
        // the source folder's copy, for hot reload while working on the engine
        if (!sourceFolder.empty()) {
            if (std::ifstream file(sourceFolder / name, std::ios::binary); file) {
                return std::string(std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{});
            }
        }
        return std::string(found->text);
    }
}
