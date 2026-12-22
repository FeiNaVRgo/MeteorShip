#ifndef METEORSHIP_DEFINITIONJSON_H
#define METEORSHIP_DEFINITIONJSON_H

// How the definition files write the types that aren't simply an object of their fields: "false"
// for none, a map by damage type. With these, a definition's field of such a type is read like
// any other (json::readFields). Include it wherever a definition is read.

#include <string>
#include <string_view>
#include <vector>

#include "engine/Files/Json.h"
#include "engine/Files/JsonFields.h"
#include "engine/Graphics/Light.h"
#include "game/Combat/Damage.h"
#include "game/Combat/HealthBar.h"
#include "game/Content/Definitions.h"

namespace ms::engine::files::json {
    // "light": { "color", "intensity", "radius", "offset": [x, y], "flicker", "fade" }, or false
    // for none: a light that reaches nowhere (radius 0)
    template<>
    struct Decoder<graphics::Light> {
        static graphics::Light decode(const Value& value, const std::string_view field, const std::string_view where) {
            if (value.is_bool()) {
                if (value.as_bool()) wrongType(field, "an object or false", where);
                return {.radius = 0.f};
            }
            if (!value.is_object()) wrongType(field, "an object", where);
            return readFields<graphics::Light>(Reader(value.as_object(), std::string(where)));
        }
    };

    // "health_bar": { "width", "height", "above", "color", "low_color", "low_below", "always" },
    // or false for none
    template<>
    struct Decoder<combat::HealthBar> {
        static combat::HealthBar decode(const Value& value, const std::string_view field, const std::string_view where) {
            if (value.is_bool()) {
                if (value.as_bool()) wrongType(field, "false or an object", where);
                return {.visible = false};
            }
            if (!value.is_object()) wrongType(field, "an object", where);
            return readFields<combat::HealthBar>(Reader(value.as_object(), std::string(where)));
        }
    };

    // "resistances": { "fire": 0.5, "explosion": 0, "slow": 0.4 }: damage multipliers by type, and
    // how much of a slow it takes
    template<>
    struct Decoder<combat::Resistances> {
        static combat::Resistances decode(const Value& value, const std::string_view field, const std::string_view where) {
            if (!value.is_object()) wrongType(field, "an object like {\"fire\": 0.5}", where);
            combat::Resistances resistances;
            for (const auto& entry : value.as_object()) {
                const std::string type(entry.key());
                const std::string name = std::string(field) + "." + type;
                const auto factor = as<float>(entry.value(), name, where);
                if (factor < 0.f) fail("'" + name + "' must not be negative", where);
                if (type == "slow") resistances.slow = factor;
                else resistances.factors[as<combat::DamageType>(Value(type), name, where)] = factor;
            }
            return resistances;
        }
    };

    // "spawn": { "tiers": [...], "weights": [...] }, true, or false for never (SpawnTiers)
    template<>
    struct Decoder<content::SpawnTiers> {
        static content::SpawnTiers decode(const Value& value, const std::string_view field, const std::string_view where) {
            content::SpawnTiers spawn;
            if (value.is_bool()) {
                spawn.never = !value.as_bool();
                return spawn;
            }
            if (!value.is_object()) wrongType(field, "an object", where);
            const std::string name(field);
            const Reader reader(value.as_object(), std::string(where));
            spawn.tiers = reader.required<std::vector<int>>("tiers");
            for (const int tier : spawn.tiers) {
                if (tier < 0 || tier > content::MaxLootTier) {
                    reader.fail("'" + name + "' tiers go from 0 to " + std::to_string(content::MaxLootTier));
                }
            }
            // no tiers at all: it never turns up by itself
            spawn.never = spawn.tiers.empty();
            if (reader.has("weights")) {
                spawn.weights = reader.required<std::vector<float>>("weights");
                if (spawn.weights.size() != spawn.tiers.size()) reader.fail("'" + name + "' needs one weight per tier");
                for (const float weight : spawn.weights) {
                    if (weight < 0.f) reader.fail("'" + name + "' weights must not be negative");
                }
            }
            return spawn;
        }
    };
}

#endif //METEORSHIP_DEFINITIONJSON_H
