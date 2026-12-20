#ifndef METEORSHIP_JSONFIELDS_H
#define METEORSHIP_JSONFIELDS_H

// A struct read from a hand-written JSON object by reflection: each public field (its base
// classes' too) by its name in snake_case, as the marks on it say (engine/Files/JsonMarks.h).
//
//   const auto stats  = json::readFields<TurretStats>(definition.child("stats"));
//   const auto pickup = json::readFields(reader, PickupTuning{.throwSpeed = 400.f}); // other defaults
//
// What the file leaves out keeps the value it had; what is wrong fails with Reader's messages
// ("'drag' must not be negative in scout.json"). Keys no field has are ignored.
//
// A field is of a type json::Decoder can make (numbers, strings, enums, vectors, colours...;
// specialize it to teach every reader a new type), an optional of one, or a plain struct, which
// is an object in the file and read the same way. Anything else must be MS_JSON_HIDDEN.
//
// (Save files are written and read by engine/Saves/Serialization.h: those are the game's own,
// these are written by people.)

#if defined(__cpp_impl_reflection)
#include <meta>
#endif

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

#include "engine/Core/FieldInfo.h"
#include "engine/Core/Reflection.h"
#include "engine/Files/Json.h"
#include "engine/Files/JsonMarks.h"
#include "engine/Scripting/LuaMarks.h"

namespace ms::engine::files::json {
#if defined(__cpp_impl_reflection)
    namespace detail {
        using scripting::hasMark;

        template<typename T>
        inline constexpr bool isOptional = false;
        template<typename T>
        inline constexpr bool isOptional<std::optional<T>> = true;

        // "pickupRadius" -> "pickup_radius", or its MS_JSON_NAME
        template<std::meta::info Field>
        std::string fieldName() {
            if constexpr (hasMark<FieldName>(Field)) {
                static constexpr auto marked =
                    std::meta::extract<FieldName>(std::meta::annotations_of_with_type(Field, ^^FieldName)[0]);
                return std::string(marked.name.view());
            } else {
                return core::toSnakeCase(std::meta::identifier_of(Field));
            }
        }

        // what the marks allow the value to be
        template<std::meta::info Field, typename V>
        void limit(const Reader& from, const std::string& name, V& value) {
            if constexpr (hasMark<FieldNotNegative>(Field)) {
                if (value < V{}) from.fail("'" + name + "' must not be negative");
            }
            if constexpr (hasMark<FieldAboveZero>(Field)) {
                if (value <= V{}) from.fail("'" + name + "' must be greater than zero");
            }
            if constexpr (hasMark<FieldClamped>(Field)) {
                constexpr auto range =
                    std::meta::extract<FieldClamped>(std::meta::annotations_of_with_type(Field, ^^FieldClamped)[0]);
                value = std::clamp(value, static_cast<V>(range.least), static_cast<V>(range.most));
            }
        }

        template<typename T>
        void readInto(const Reader& from, T& into) {
            static constexpr auto bases =
                std::define_static_array(std::meta::bases_of(^^T, std::meta::access_context::unchecked()));
            template for (constexpr auto base : bases) {
                readInto(from, static_cast<typename [:std::meta::type_of(base):]&>(into));
            }
            static constexpr auto fields =
                std::define_static_array(std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::unchecked()));
            template for (constexpr auto field : fields) {
                if constexpr (core::isDescribedField(field) && !hasMark<FieldHidden>(field)) {
                    using F = typename [:std::meta::type_of(field):];
                    auto& value = into.[:field:];
                    const std::string name = fieldName<field>();
                    if constexpr (hasMark<FieldRequired>(field)) (void)from.requiredValue(name);
                    if constexpr (isOptional<F>) {
                        using V = typename F::value_type;
                        static_assert(Decodable<V>, "json::Decoder can't make this optional field: teach it, or mark it MS_JSON_HIDDEN");
                        if (auto given = from.template optional<V>(name)) {
                            limit<field>(from, name, *given);
                            value = std::move(given);
                        }
                    } else if constexpr (Decodable<F>) {
                        if (const auto* given = from.find(name)) {
                            value = as<F>(*given, name, from.where());
                            limit<field>(from, name, value);
                        }
                    } else {
                        static_assert(std::is_class_v<F> && std::is_aggregate_v<F>,
                                      "json::Decoder can't make this field: teach it, or mark it MS_JSON_HIDDEN");
                        if (from.has(name)) readInto(from.child(name), value);
                    }
                }
            }
        }
    }

    template<typename T>
    [[nodiscard]] T readFields(const Reader& from, T values = {}) {
        detail::readInto(from, values);
        return values;
    }
#else
    // clangd only: declared, never defined
    template<typename T>
    [[nodiscard]] T readFields(const Reader& from, T values = {});
#endif
}

#endif //METEORSHIP_JSONFIELDS_H
