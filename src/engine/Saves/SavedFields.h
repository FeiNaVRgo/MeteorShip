#ifndef METEORSHIP_SAVEDFIELDS_H
#define METEORSHIP_SAVEDFIELDS_H

// The fields of a component a save keeps, when its mark says .save = true
// (engine/ECS/ComponentMark.h): every public field but those marked MS_NOT_SAVED (a
// callback, a pointer, a handle that means nothing after a load, what the component's
// definition gives it again anyway). A component with JSON of its own (a tag_invoke,
// Serialization.h: Transform) is kept whole that way. Fields go by their C++ names.
//
// A component that keeps only some of what it holds, in its own way (abilities: the
// time left on each, by name, while the Lua functions come from the pilot again), gives
// itself both of these, and a load leaves the rest of it as it is:
//
//   [[nodiscard]] boost::json::value saveState() const;
//   void loadState(const boost::json::value& json); // throws JsonError when it doesn't fit
//
//   struct MS_COMPONENT_WITH(.save = true) Health {
//       float current = 100.f;
//       float max = 100.f;
//       MS_NOT_SAVED bool dead = false;
//       MS_NOT_SAVED engine::ecs::Entity lastAttacker = engine::ecs::NullEntity;
//   };
//
// Like the other marks, MS_NOT_SAVED is a C++26 annotation, empty for clang (clangd).

#if defined(__cpp_impl_reflection)
#include <meta>
#endif

#include <concepts>

#include <boost/json.hpp>

#include "engine/Core/FieldInfo.h"
#include "engine/Saves/Serialization.h"
#include "engine/Saves/SaveMarks.h"
#include "engine/Scripting/LuaMarks.h"

namespace ms::engine::saves {
#if defined(__cpp_impl_reflection)
    namespace detail {
        consteval bool savedField(const std::meta::info field) {
            return core::isDescribedField(field) && !scripting::hasMark<NotSaved>(field);
        }

        template<typename T>
        consteval auto savedFieldsOf() {
            return std::define_static_array(std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::unchecked()));
        }
    }

    // a component that saves its state in its own way (see above)
    template<typename T>
    concept HasSavedState = requires(const T& value, T& target, const boost::json::value& json) {
        { value.saveState() } -> std::convertible_to<boost::json::value>;
        target.loadState(json);
    };

    // the saved fields of `value` as a JSON object (or its own JSON)
    template<typename T>
    boost::json::value encodeSaved(const T& value) {
        if constexpr (HasSavedState<T>) {
            return value.saveState();
        } else if constexpr (detail::has_custom_to_json<T>) {
            return encode(value);
        } else {
            boost::json::object object;
            static constexpr auto fields = detail::savedFieldsOf<T>();
            template for (constexpr auto field : fields) {
                if constexpr (detail::savedField(field)) {
                    object[detail::to_boost_sv(std::meta::identifier_of(field))] = encode(value.[:field:]);
                }
            }
            return object;
        }
    }

    // Reads them back into `value`: a field the JSON leaves out keeps what it has, and the
    // ones a save leaves out are never touched. Throws JsonError naming what doesn't fit.
    template<typename T>
    void decodeSaved(const boost::json::value& json, T& value) {
        if constexpr (HasSavedState<T>) {
            value.loadState(json);
        } else if constexpr (detail::has_custom_from_json<T>) {
            value = decode<T>(json);
        } else {
            const auto& object = detail::expect_object(json);
            static constexpr auto fields = detail::savedFieldsOf<T>();
            template for (constexpr auto field : fields) {
                if constexpr (detail::savedField(field)) {
                    constexpr auto name = std::meta::identifier_of(field);
                    if (const auto* saved = object.if_contains(detail::to_boost_sv(name))) {
                        try {
                            decode_into(*saved, value.[:field:]);
                        } catch (JsonError& error) {
                            error.prepend_field(name);
                            throw;
                        }
                    }
                }
            }
        }
    }
#else
    // clangd only: declared, never defined
    template<typename T>
    boost::json::value encodeSaved(const T& value);
    template<typename T>
    void decodeSaved(const boost::json::value& json, T& value);
#endif
}

#endif //METEORSHIP_SAVEDFIELDS_H
