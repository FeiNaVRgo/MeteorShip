#ifndef METEORSHIP_SAVEMARKS_H
#define METEORSHIP_SAVEMARKS_H

// MS_NOT_SAVED: a field of a component its mark keeps in saves (.save = true) that a save
// leaves out (engine/Saves/SavedFields.h). A C++26 annotation, empty for clang (clangd).

namespace ms::engine::saves {
    // a field a save leaves out
    struct NotSaved {};
}

#if defined(__cpp_impl_reflection)
#define MS_NOT_SAVED [[=::ms::engine::saves::NotSaved{}]]
#else
#define MS_NOT_SAVED
#endif

#endif //METEORSHIP_SAVEMARKS_H
