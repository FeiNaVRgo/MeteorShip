#ifndef METEORSHIP_JSON_H
#define METEORSHIP_JSON_H

// Typed reading of hand-written JSON (entity definitions, sprite sheets, waves, the
// ship file). Every loader reads fields the same way and fails with the same kind of
// message: "'damage' must be a number in assets/entities/spells/bolt.json".
//
//   const json::Reader spell(object, path.string());
//   const auto id      = spell.required<std::string>("id");
//   const auto damage  = spell.optional<float>("damage");           // std::optional<float>
//   const auto shuffle = spell.get("shuffle", false);               // with a fallback
//   const auto trigger = spell.get("trigger", TriggerType::None);   // enums by snake_case name
//
// Which C++ types can be read is decided by json::Decoder<T>; specialize it to teach
// every reader a new type.

#include <charconv>
#include <cmath>
#include <concepts>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include <boost/json.hpp>
#include <SFML/Graphics/Color.hpp>
#include <SFML/System/Vector2.hpp>

#include "engine/Files/FileIO.h"
#include "engine/Core/Reflection.h"

namespace ms::engine::files::json {
    using Value = boost::json::value;
    using Object = boost::json::object;
    using Array = boost::json::array;

    [[nodiscard]] inline boost::json::string_view key(const std::string_view name) {
        return {name.data(), name.size()};
    }

    // "<what> in <where>", or just <what> when there is no where
    [[noreturn]] inline void fail(const std::string_view what, const std::string_view where) {
        std::string message(what);
        if (!where.empty()) {
            message += " in ";
            message += where;
        }
        throw std::runtime_error(message);
    }

    [[noreturn]] inline void wrongType(const std::string_view field, const std::string_view expected,
                                       const std::string_view where) {
        fail("'" + std::string(field) + "' must be " + std::string(expected), where);
    }

    // How a JSON value becomes a T. decode(value, field, where) throws through fail().
    template<typename T>
    struct Decoder;

    template<typename T>
    concept Decodable = requires(const Value& value, std::string_view text) {
        { Decoder<T>::decode(value, text, text) } -> std::convertible_to<T>;
    };

    template<Decodable T>
    [[nodiscard]] T as(const Value& value, const std::string_view field, const std::string_view where = {}) {
        return Decoder<T>::decode(value, field, where);
    }

    template<>
    struct Decoder<bool> {
        static bool decode(const Value& value, const std::string_view field, const std::string_view where) {
            if (!value.is_bool()) wrongType(field, "true or false", where);
            return value.as_bool();
        }
    };

    template<>
    struct Decoder<std::string> {
        static std::string decode(const Value& value, const std::string_view field, const std::string_view where) {
            if (!value.is_string()) wrongType(field, "a string", where);
            const auto& text = value.as_string();
            return {text.data(), text.size()};
        }
    };

    // finite, and inside the type's range
    template<std::floating_point F>
    struct Decoder<F> {
        static F decode(const Value& value, const std::string_view field, const std::string_view where) {
            if (!value.is_number()) wrongType(field, "a number", where);
            const double number = value.to_number<double>();
            if (!std::isfinite(number) || number < std::numeric_limits<F>::lowest() ||
                number > std::numeric_limits<F>::max()) {
                wrongType(field, "a finite number", where);
            }
            return static_cast<F>(number);
        }
    };

    // whole numbers only (32 and 32.0 both work); unsigned types reject negatives
    template<std::integral I>
        requires(!std::same_as<I, bool>)
    struct Decoder<I> {
        static I decode(const Value& value, const std::string_view field, const std::string_view where) {
            if (value.is_int64() && std::in_range<I>(value.as_int64())) return static_cast<I>(value.as_int64());
            if (value.is_uint64() && std::in_range<I>(value.as_uint64())) return static_cast<I>(value.as_uint64());
            if (value.is_double()) {
                const double number = value.as_double();
                if (std::isfinite(number) && std::floor(number) == number &&
                    number >= static_cast<double>(std::numeric_limits<I>::lowest()) &&
                    number < std::ldexp(1.0, std::numeric_limits<I>::digits)) {
                    return static_cast<I>(number);
                }
            }
            if constexpr (std::is_unsigned_v<I>) {
                wrongType(field, "a non-negative whole number", where);
            } else {
                if (value.is_number()) fail("'" + std::string(field) + "' is out of range", where);
                wrongType(field, "a whole number", where);
            }
        }
    };

    // a string naming an enumerator in snake_case: "bi_directional" for BiDirectional
    template<core::ReflectableEnum E>
    struct Decoder<E> {
        static E decode(const Value& value, const std::string_view field, const std::string_view where) {
            const auto name = Decoder<std::string>::decode(value, field, where);
            if (const auto result = core::enumFromName<E>(name)) return *result;
            fail("unknown " + std::string(field) + " '" + name + "' (use " + core::enumNameList<E>() + ")", where);
        }
    };

    template<>
    struct Decoder<Object> {
        static Object decode(const Value& value, const std::string_view field, const std::string_view where) {
            if (!value.is_object()) wrongType(field, "an object", where);
            return value.as_object();
        }
    };

    template<Decodable T>
    struct Decoder<std::vector<T>> {
        static std::vector<T> decode(const Value& value, const std::string_view field, const std::string_view where) {
            if (!value.is_array()) wrongType(field, "an array", where);
            const std::string element = std::string(field) + "[]";
            std::vector<T> result;
            result.reserve(value.as_array().size());
            for (const auto& item : value.as_array()) result.push_back(as<T>(item, element, where));
            return result;
        }
    };

    // [x, y]
    template<>
    struct Decoder<sf::Vector2f> {
        static sf::Vector2f decode(const Value& value, const std::string_view field, const std::string_view where) {
            if (!value.is_array() || value.as_array().size() != 2) wrongType(field, "[x, y]", where);
            const std::string name(field);
            return {as<float>(value.as_array()[0], name + ".x", where),
                    as<float>(value.as_array()[1], name + ".y", where)};
        }
    };

    // [r, g, b], [r, g, b, a] (0-255) or "#rrggbb"
    template<>
    struct Decoder<sf::Color> {
        static std::uint8_t channel(const Value& value, const std::string_view field, const std::string_view where) {
            const int channel = as<int>(value, field, where);
            if (channel < 0 || channel > 255) fail("'" + std::string(field) + "' channels must be 0-255", where);
            return static_cast<std::uint8_t>(channel);
        }

        static sf::Color decode(const Value& value, const std::string_view field, const std::string_view where) {
            if (value.is_string()) {
                const auto& text = value.as_string();
                unsigned rgb = 0;
                if (text.size() != 7 || text[0] != '#' ||
                    std::from_chars(text.data() + 1, text.data() + 7, rgb, 16).ptr != text.data() + 7) {
                    wrongType(field, "\"#rrggbb\" or [r, g, b]", where);
                }
                return {static_cast<std::uint8_t>(rgb >> 16), static_cast<std::uint8_t>(rgb >> 8),
                        static_cast<std::uint8_t>(rgb)};
            }
            if (!value.is_array() || value.as_array().size() < 3 || value.as_array().size() > 4) {
                wrongType(field, "\"#rrggbb\" or [r, g, b]", where);
            }
            const auto& parts = value.as_array();
            return {channel(parts[0], field, where), channel(parts[1], field, where), channel(parts[2], field, where),
                    parts.size() == 4 ? channel(parts[3], field, where) : std::uint8_t{255}};
        }
    };

    // One JSON object and where it came from (a file name), so every read can name both.
    class Reader {
        const Object* object_;
        std::string where_;

    public:
        Reader(const Object& object, std::string where) : object_(&object), where_(std::move(where)) {}

        [[nodiscard]] const Object& object() const { return *object_; }
        [[nodiscard]] const std::string& where() const { return where_; }
        [[nodiscard]] bool has(const std::string_view name) const { return object_->contains(key(name)); }
        [[nodiscard]] const Value* find(const std::string_view name) const { return object_->if_contains(key(name)); }

        [[noreturn]] void fail(const std::string_view what) const { json::fail(what, where_); }

        [[nodiscard]] const Value& requiredValue(const std::string_view name) const {
            if (const auto* value = find(name)) return *value;
            fail("missing '" + std::string(name) + "'");
        }

        template<Decodable T>
        [[nodiscard]] T required(const std::string_view name) const {
            return as<T>(requiredValue(name), name, where_);
        }

        template<Decodable T>
        [[nodiscard]] std::optional<T> optional(const std::string_view name) const {
            const auto* value = find(name);
            return value ? std::optional<T>(as<T>(*value, name, where_)) : std::nullopt;
        }

        template<Decodable T>
        [[nodiscard]] T get(const std::string_view name, T fallback) const {
            const auto* value = find(name);
            return value ? as<T>(*value, name, where_) : std::move(fallback);
        }

        // a nested object, read with the same file name
        [[nodiscard]] Reader child(const std::string_view name) const {
            const auto& value = requiredValue(name);
            if (!value.is_object()) wrongType(name, "an object", where_);
            return {value.as_object(), where_};
        }

        // get() for numbers that must not be negative / must be above zero
        template<typename N>
        [[nodiscard]] N nonNegative(const std::string_view name, const N fallback) const {
            const N value = get<N>(name, fallback);
            if (value < N{}) fail("'" + std::string(name) + "' must not be negative");
            return value;
        }

        template<typename N>
        [[nodiscard]] N positive(const std::string_view name, const N fallback) const {
            const N value = get<N>(name, fallback);
            if (value <= N{}) fail("'" + std::string(name) + "' must be greater than zero");
            return value;
        }
    };

    // the text parsed; throws when it isn't JSON
    [[nodiscard]] inline Value parse(const std::string_view text, const std::string_view where) {
        boost::system::error_code error;
        auto value = boost::json::parse(key(text), error);
        if (error) json::fail("invalid JSON (" + error.message() + ")", where);
        return value;
    }

    // a file whose root must be a JSON object; throws if it can't be read or isn't one
    [[nodiscard]] inline Object readObjectFile(const std::filesystem::path& path, const std::string_view what) {
        auto parsed = parse(readTextFile(path, what), path.string());
        if (!parsed.is_object()) json::fail(std::string(what) + ": the root must be a JSON object", path.string());
        return std::move(parsed.as_object());
    }
}

#endif //METEORSHIP_JSON_H
