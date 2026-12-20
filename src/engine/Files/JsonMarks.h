#ifndef METEORSHIP_JSONMARKS_H
#define METEORSHIP_JSONMARKS_H

// Marks on a field that say how a hand-written JSON file gives it, for structs read field by
// field with json::readFields (engine/Files/JsonFields.h). Without any, a field is read by its
// name in snake_case and keeps its default when the file leaves it out.
//
//   struct PickupTuning {
//       MS_JSON_NAME("radius") MS_JSON_NOT_NEGATIVE float pickupRadius = 30.f; // "radius"
//       MS_JSON_NOT_NEGATIVE float magnetRadius = 180.f;                       // "magnet_radius"
//       MS_JSON_HIDDEN float spinSpeed = 90.f;                                 // files can't set it
//   };
//
//   MS_JSON_NAME("radius")       its name in the file, instead of its C++ name in snake_case
//   MS_JSON_REQUIRED             the file must give it
//   MS_JSON_HIDDEN               not read: the code sets it, or a loader reads it its own way
//   MS_JSON_NOT_NEGATIVE         below zero is a mistake: the file is refused, and says so
//   MS_JSON_ABOVE_ZERO           so is zero
//   MS_JSON_CLAMPED(least, most) brought into that range, quietly (after the two above)
//
// Like the component marks (engine/ECS/ComponentMark.h), these are C++26 annotations that only
// GCC reads; for clang (clangd in an IDE) they are empty. This header needs no JSON library: a
// header with a struct that files give includes only this.

#include "engine/Core/MarkName.h"

namespace ms::engine::files::json {
    struct FieldHidden {};
    struct FieldRequired {};
    struct FieldNotNegative {};
    struct FieldAboveZero {};
    struct FieldName {
        core::MarkName name;
    };
    struct FieldClamped {
        double least = 0.0;
        double most = 0.0;
    };
}

#if defined(__cpp_impl_reflection)
#define MS_JSON_NAME(name) [[=::ms::engine::files::json::FieldName{name}]]
#define MS_JSON_REQUIRED [[=::ms::engine::files::json::FieldRequired{}]]
#define MS_JSON_HIDDEN [[=::ms::engine::files::json::FieldHidden{}]]
#define MS_JSON_NOT_NEGATIVE [[=::ms::engine::files::json::FieldNotNegative{}]]
#define MS_JSON_ABOVE_ZERO [[=::ms::engine::files::json::FieldAboveZero{}]]
#define MS_JSON_CLAMPED(least, most) [[=::ms::engine::files::json::FieldClamped{least, most}]]
#else
#define MS_JSON_NAME(name)
#define MS_JSON_REQUIRED
#define MS_JSON_HIDDEN
#define MS_JSON_NOT_NEGATIVE
#define MS_JSON_ABOVE_ZERO
#define MS_JSON_CLAMPED(least, most)
#endif

#endif //METEORSHIP_JSONMARKS_H
