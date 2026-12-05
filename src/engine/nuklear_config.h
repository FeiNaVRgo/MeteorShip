//
// Created by iformat on 10/19/26.
//

#ifndef METEORSHIP_NUKLEAR_CONFIG_H
#define METEORSHIP_NUKLEAR_CONFIG_H

// The one place Nuklear's options are set. Every file includes Nuklear through this
// header, never <nuklear.h> directly, so all of them agree on the struct layouts.
// nuklear_impl.cpp defines METEORSHIP_NUKLEAR_IMPLEMENTATION and then includes this header.

#if defined(NK_NUKLEAR_H_) && !defined(METEORSHIP_NUKLEAR_OPTIONS)
#error "<nuklear.h> was included before nuklear_config.h; include nuklear_config.h instead"
#endif
#define METEORSHIP_NUKLEAR_OPTIONS

// vcpkg's nuklear target adds NK_IMPLEMENTATION to every file that links it, which
// would compile Nuklear into every file. Only nuklear_impl.cpp keeps it.
#if defined(NK_IMPLEMENTATION) && !defined(METEORSHIP_NUKLEAR_IMPLEMENTATION)
#undef NK_IMPLEMENTATION
#endif

#define NK_INCLUDE_FIXED_TYPES
#define NK_INCLUDE_STANDARD_IO
#define NK_INCLUDE_STANDARD_VARARGS
#define NK_INCLUDE_DEFAULT_ALLOCATOR
#define NK_INCLUDE_VERTEX_BUFFER_OUTPUT
#define NK_INCLUDE_FONT_BAKING
#define NK_INCLUDE_DEFAULT_FONT

#include <nuklear.h>

#endif //METEORSHIP_NUKLEAR_CONFIG_H
