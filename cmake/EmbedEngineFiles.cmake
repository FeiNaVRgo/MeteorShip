# Run at build time (see CMakeLists.txt, ENGINE_EMBEDDED_FILES) with -DROOT=<src/engine>,
# -DOUTPUT=<.cpp to write> and -DFILES=<paths under ROOT, separated by |>. Writes the
# definition of engine::assets::builtInFiles() (engine/Assets/EngineFiles.h): every file's
# text in a raw string literal, so the engine carries its own shaders and kernels and a
# game needs no copies of them. Runs only when one of the files changed.
string(REPLACE "|" ";" files "${FILES}")
set(entries "")
foreach(name IN LISTS files)
    file(READ "${ROOT}/${name}" text)
    string(FIND "${text}" ")ms_embed\"" clash)
    if(NOT clash EQUAL -1)
        message(FATAL_ERROR "${ROOT}/${name} contains )ms_embed\", which ends the raw string it is built into")
    endif()
    string(APPEND entries "        {\"${name}\", R\"ms_embed(${text})ms_embed\"},\n")
endforeach()
set(source "// Made by cmake/EmbedEngineFiles.cmake from the files under src/engine it names; don't edit.
#include \"engine/Assets/EngineFiles.h\"

namespace ms::engine::assets {
    std::span<const EngineFile> builtInFiles() {
        static constexpr EngineFile files[] = {
${entries}        };
        return files;
    }
}
")
file(WRITE "${OUTPUT}" "${source}")
