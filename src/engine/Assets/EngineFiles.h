#ifndef METEORSHIP_ENGINEFILES_H
#define METEORSHIP_ENGINEFILES_H

// The files the engine itself needs, built into it with #embed (EngineFiles.cpp), so a
// game carries no copies: the render pipeline's shaders (Graphics/shaders) and the OpenCL
// collision kernel (Physics/detect_collision.cl). Each is named by its path under
// src/engine. The AssetManager loads the shaders as programs "engine/<name>"; a game
// replaces one on purpose with a file in its shader folder's engine/ subfolder.

#include <filesystem>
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

    // Where engineFile() looks first: the engine's source folder (src/engine) while working
    // on the engine, so F5 picks up an edited shader. Empty (the default): only the
    // built-in copies, as in a build you hand out. The App sets it from AppInfo::engineSource.
    void setEngineSourceFolder(std::filesystem::path folder);
    [[nodiscard]] const std::filesystem::path& engineSourceFolder();

    // The text of an engine file: the source folder's copy when there is one (above),
    // otherwise the built-in one. nullopt for a name the engine doesn't have.
    [[nodiscard]] std::optional<std::string> engineFile(std::string_view name);
}

#endif //METEORSHIP_ENGINEFILES_H
