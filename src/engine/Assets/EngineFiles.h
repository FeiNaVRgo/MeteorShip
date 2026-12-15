#ifndef METEORSHIP_ENGINEFILES_H
#define METEORSHIP_ENGINEFILES_H

// The files the engine itself needs, built into it (cmake/EmbedEngineFiles.cmake), so a
// game carries no copies: the render pipeline's shaders (Graphics/shaders) and the OpenCL
// collision kernel (Physics/detect_collision.cl). Each is named by its path under
// src/engine. A game replaces an engine shader with a file of the same name in its own
// shader folder (AssetManager).

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace ms::engine::assets {
    struct EngineFile {
        std::string_view name; // its path under src/engine: "Graphics/shaders/composite.frag"
        std::string_view text;
    };

    // every built-in file, as it was when the engine was built
    [[nodiscard]] std::span<const EngineFile> builtInFiles();

    // The text of an engine file. A development build (METEORSHIP_DATA_FROM_SOURCE) reads
    // it from the source folder, so an edited shader shows up with F5; otherwise, or when
    // that copy is missing, the built-in one. nullopt for a name the engine doesn't have.
    [[nodiscard]] std::optional<std::string> engineFile(std::string_view name);
}

#endif //METEORSHIP_ENGINEFILES_H
