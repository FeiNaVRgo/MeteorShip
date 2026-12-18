// Reflection-driven JSON (de)serialization: encode(value) / decode<T>(json) /
// decode_into(json, value) for any aggregate, container, optional or enum, field by field,
// with error paths such as "window.width: expected number". Archive.h puts << and >> on
// top; SaveFile.h keeps one value in a versioned file. Types that need their own format provide
// tag_invoke(to_json_tag, ...) / tag_invoke(from_json_tag, std::type_identity<T>, ...).
//
// Clang (and so CLion's clangd) can't parse reflection yet, so the few reflection
// helpers below are only declared for it (see the #elif blocks). The game itself is
// always built by GCC.


#ifndef METEORSHIP_SERIALIZATION_H
#define METEORSHIP_SERIALIZATION_H

#include <array>
#include <cmath>
#include <limits>
#include <boost/json.hpp>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#if defined(__cpp_impl_reflection)
#include <meta>
#endif
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>


namespace ms::engine::saves {

    using Error = std::string;

    struct to_json_tag {};
    struct from_json_tag {};

    class JsonError : public std::runtime_error {
        std::string path_;
        std::string message_;
        std::string full_;

        void rebuild() {
            std::string_view p = path_;
            if (!p.empty() && p.front() == '.') p.remove_prefix(1);
            full_.clear();
            if (!p.empty()) {
                full_.append(p);
                full_ += ": ";
            }
            full_ += message_;
        }

    public:
        explicit JsonError(std::string message) : std::runtime_error(""), message_(std::move(message)) {
            rebuild();
        }

        void prepend_field(std::string_view name) {
            path_.insert(0, name.data(), name.size());
            path_.insert(path_.begin(), '.');
            rebuild();
        }
        void prepend_index(std::size_t i) {
            path_.insert(0, "[" + std::to_string(i) + "]");
            rebuild();
        }
        void prepend_key(std::string_view key) {
            path_.insert(0, "[\"" + std::string(key) + "\"]");
            rebuild();
        }

        const std::string& path() const noexcept { return path_; }
        const std::string& message() const noexcept { return message_; }
        const char* what() const noexcept override { return full_.c_str(); }
    };

    namespace detail {
        template<typename...>
        inline constexpr bool dependent_false_v = false;

        template<typename T> struct is_std_vector : std::false_type {};
        template<typename T, typename A> struct is_std_vector<std::vector<T, A>> : std::true_type {};

        template<typename T> struct is_std_array : std::false_type {};
        template<typename T, std::size_t N> struct is_std_array<std::array<T, N>> : std::true_type {};

        template<typename T> struct is_std_optional : std::false_type {};
        template<typename T> struct is_std_optional<std::optional<T>> : std::true_type {};

        template<typename T> struct is_std_pair : std::false_type {};
        template<typename A, typename B> struct is_std_pair<std::pair<A, B>> : std::true_type {};

        template<typename T> struct is_unique_ptr : std::false_type {};
        template<typename T, typename D> struct is_unique_ptr<std::unique_ptr<T, D>> : std::true_type {};

        template<typename T> struct is_string_map : std::false_type {};
        template<typename V, typename C, typename A>
        struct is_string_map<std::map<std::string, V, C, A>> : std::true_type {};
        template<typename V, typename H, typename E, typename A>
        struct is_string_map<std::unordered_map<std::string, V, H, E, A>> : std::true_type {};

        template<typename T>
        concept has_custom_to_json = requires(const T& v) {
            { tag_invoke(to_json_tag{}, v) } -> std::convertible_to<boost::json::value>;
        };

        template<typename T>
        concept has_custom_from_json = requires(const boost::json::value& jv) {
            { tag_invoke(from_json_tag{}, std::type_identity<T>{}, jv) } -> std::same_as<T>;
        };

#if defined(__cpp_impl_reflection)
        template<typename T>
        inline constexpr auto members_v = std::define_static_array(
            std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::unchecked()));

        template<typename T>
        inline constexpr auto bases_v = std::define_static_array(
            std::meta::bases_of(^^T, std::meta::access_context::unchecked()));
#elif defined(__clang__)
        // clangd only: no members, no bases
        template<typename T>
        inline constexpr std::array<int, 0> members_v{};

        template<typename T>
        inline constexpr std::array<int, 0> bases_v{};
#else
#error "Serialization.h needs C++26 reflection: build with GCC 16+ and -freflection"
#endif

        inline boost::json::string_view to_boost_sv(std::string_view sv) noexcept {
            return {sv.data(), sv.size()};
        }

        inline std::string kind_name(const boost::json::value& jv) {
            const auto sv = boost::json::to_string(jv.kind());
            return std::string(sv.data(), sv.size());
        }

        inline const boost::json::object& expect_object(const boost::json::value& jv) {
            if (!jv.is_object()) throw JsonError("expected object, got " + kind_name(jv));
            return jv.get_object();
        }

        inline const boost::json::array& expect_array(const boost::json::value& jv) {
            if (!jv.is_array()) throw JsonError("expected array, got " + kind_name(jv));
            return jv.get_array();
        }

        inline const boost::json::array& expect_array_of_size(const boost::json::value& jv, std::size_t n) {
            const auto& arr = expect_array(jv);
            if (arr.size() != n) {
                throw JsonError("expected array of " + std::to_string(n) + " elements, got " +
                                std::to_string(arr.size()));
            }
            return arr;
        }

        template<typename N>
        N read_number(const boost::json::value& jv) {
            // JSON has no infinity: a non-finite float is written as one of these (to_json)
            if constexpr (std::floating_point<N>) {
                if (jv.is_string()) {
                    const auto& text = jv.get_string();
                    if (text == "inf") return std::numeric_limits<N>::infinity();
                    if (text == "-inf") return -std::numeric_limits<N>::infinity();
                    if (text == "nan") return std::numeric_limits<N>::quiet_NaN();
                }
            }
            if (!jv.is_number()) throw JsonError("expected number, got " + kind_name(jv));
            boost::system::error_code ec;
            const N n = jv.to_number<N>(ec);
            if (ec) throw JsonError("number not representable: " + ec.message());
            return n;
        }

        inline void pretty_print(std::string& out, const boost::json::value& jv, int indent = 0) {
            const std::string pad(indent, ' ');
            const std::string inner_pad(indent + 2, ' ');

            switch (jv.kind()) {
                case boost::json::kind::object: {
                    const auto& obj = jv.get_object();
                    if (obj.empty()) {
                        out += "{}";
                        return;
                    }
                    out += "{\n";
                    bool first = true;
                    for (const auto& kv : obj) {
                        if (!first) out += ",\n";
                        first = false;
                        out += inner_pad;
                        out += boost::json::serialize(boost::json::value(kv.key()));
                        out += ": ";
                        pretty_print(out, kv.value(), indent + 2);
                    }
                    out += "\n" + pad + "}";
                    break;
                }
                case boost::json::kind::array: {
                    const auto& arr = jv.get_array();
                    if (arr.empty()) {
                        out += "[]";
                        return;
                    }
                    out += "[\n";
                    for (std::size_t i = 0; i < arr.size(); ++i) {
                        if (i > 0) out += ",\n";
                        out += inner_pad;
                        pretty_print(out, arr[i], indent + 2);
                    }
                    out += "\n" + pad + "]";
                    break;
                }
                default:
                    out += boost::json::serialize(jv);
                    break;
            }
        }

        template<typename T>
        boost::json::value to_json(const T& val);

        template<typename T>
        void from_json_into(const boost::json::value& jv, T& val);

        template<typename T>
        T from_json_new(const boost::json::value& jv);

        template<typename V>
        V read_element(const boost::json::array& arr, std::size_t i) {
            try {
                return from_json_new<V>(arr[i]);
            } catch (JsonError& e) {
                e.prepend_index(i);
                throw;
            }
        }

        template<typename M>
        M read_member(const boost::json::object& obj, std::string_view name) {
            const auto* field = obj.if_contains(to_boost_sv(name));
            if (!field) throw JsonError("missing required field '" + std::string(name) + "'");
            try {
                return from_json_new<M>(*field);
            } catch (JsonError& e) {
                e.prepend_field(name);
                throw;
            }
        }

#if defined(__cpp_impl_reflection)
        template<typename T>
        void members_to_json(const T& val, boost::json::object& obj) {
            template for (constexpr auto base : bases_v<T>) {
                static_assert(std::meta::is_public(base), "saves: base classes must be public");
                using B = typename [:std::meta::type_of(base):];
                members_to_json<B>(static_cast<const B&>(val), obj);
            }
            template for (constexpr auto mem : members_v<T>) {
                obj.insert_or_assign(to_boost_sv(std::meta::identifier_of(mem)), to_json(val.[:mem:]));
            }
        }

        template<typename T>
        void members_from_json(const boost::json::object& obj, T& val) {
            template for (constexpr auto base : bases_v<T>) {
                static_assert(std::meta::is_public(base), "saves: base classes must be public");
                using B = typename [:std::meta::type_of(base):];
                members_from_json<B>(obj, static_cast<B&>(val));
            }
            template for (constexpr auto mem : members_v<T>) {
                if (const auto* field = obj.if_contains(to_boost_sv(std::meta::identifier_of(mem)))) {
                    try {
                        from_json_into(*field, val.[:mem:]);
                    } catch (JsonError& e) {
                        e.prepend_field(std::meta::identifier_of(mem));
                        throw;
                    }
                }
            }
        }

        template<typename T>
        T object_to_new(const boost::json::object& obj);

        template<typename T, std::size_t... B, std::size_t... M>
        T construct_aggregate(const boost::json::object& obj, std::index_sequence<B...>,
                              std::index_sequence<M...>) {
            return T{object_to_new<typename [:std::meta::type_of(bases_v<T>[B]):]>(obj)...,
                     read_member<typename [:std::meta::type_of(members_v<T>[M]):]>(
                         obj, std::meta::identifier_of(members_v<T>[M]))...};
        }
#else
        // clangd only: declared, never defined
        template<typename T>
        void members_to_json(const T& val, boost::json::object& obj);

        template<typename T>
        void members_from_json(const boost::json::object& obj, T& val);

        template<typename T>
        T object_to_new(const boost::json::object& obj);

        template<typename T, std::size_t... B, std::size_t... M>
        T construct_aggregate(const boost::json::object& obj, std::index_sequence<B...>,
                              std::index_sequence<M...>);
#endif

        template<typename T>
        T object_to_new(const boost::json::object& obj) {
            if constexpr (std::default_initializable<T>) {
                T out{};
                members_from_json(obj, out);
                return out;
            } else if constexpr (std::is_aggregate_v<T>) {
                return construct_aggregate<T>(obj, std::make_index_sequence<bases_v<T>.size()>{},
                                              std::make_index_sequence<members_v<T>.size()>{});
            } else {
                static_assert(dependent_false_v<T>,
                              "saves: type has no default constructor and is not an aggregate; "
                              "provide a tag_invoke(from_json_tag, ...) overload");
            }
        }

        template<typename T>
        boost::json::value to_json(const T& val) {
            if constexpr (has_custom_to_json<T>) {
                return boost::json::value(tag_invoke(to_json_tag{}, val));
            } else if constexpr (std::same_as<T, boost::json::value> || std::same_as<T, boost::json::object> ||
                                 std::same_as<T, boost::json::array>) {
                return boost::json::value(val); // already JSON (a saved entity's components)
            } else if constexpr (std::same_as<T, bool>) {
                return boost::json::value(val);
            } else if constexpr (std::integral<T>) {
                if constexpr (std::is_signed_v<T>) {
                    return boost::json::value(static_cast<std::int64_t>(val));
                } else {
                    return boost::json::value(static_cast<std::uint64_t>(val));
                }
            } else if constexpr (std::floating_point<T>) {
                // JSON has no infinity (a pickup that lies forever): read back by read_number
                if (std::isnan(val)) return boost::json::value("nan");
                if (std::isinf(val)) return boost::json::value(val > 0 ? "inf" : "-inf");
                return boost::json::value(static_cast<double>(val));
            } else if constexpr (std::is_enum_v<T>) {
                return to_json(static_cast<std::underlying_type_t<T>>(val));
            } else if constexpr (std::convertible_to<const T&, std::string_view>) {
                const std::string_view sv = val;
                return boost::json::value(to_boost_sv(sv));
            } else if constexpr (is_std_optional<T>::value) {
                return val.has_value() ? to_json(*val) : boost::json::value(nullptr);
            } else if constexpr (is_unique_ptr<T>::value) {
                static_assert(!std::is_polymorphic_v<typename T::element_type>,
                              "saves: unique_ptr to a polymorphic type is not supported");
                return val ? to_json(*val) : boost::json::value(nullptr);
            } else if constexpr (is_std_vector<T>::value || is_std_array<T>::value) {
                boost::json::array arr;
                arr.reserve(val.size());
                for (const auto& elem : val) arr.push_back(to_json(elem));
                return boost::json::value(std::move(arr));
            } else if constexpr (is_std_pair<T>::value) {
                boost::json::array arr;
                arr.push_back(to_json(val.first));
                arr.push_back(to_json(val.second));
                return boost::json::value(std::move(arr));
            } else if constexpr (is_string_map<T>::value) {
                boost::json::object obj;
                obj.reserve(val.size());
                for (const auto& [k, v] : val) obj.emplace(to_boost_sv(k), to_json(v));
                return boost::json::value(std::move(obj));
            } else if constexpr (std::is_class_v<T>) {
                static_assert(!std::is_polymorphic_v<T>,
                              "saves: polymorphic types are not supported; provide a tag_invoke overload");
                boost::json::object obj;
                members_to_json(val, obj);
                return boost::json::value(std::move(obj));
            } else {
                static_assert(dependent_false_v<T>, "saves: this type can't be written to JSON");
            }
        }

        template<typename T>
        void from_json_into(const boost::json::value& jv, T& val) {
            static_assert(!std::is_const_v<T>, "saves: cannot deserialize into a const object");

            if constexpr (has_custom_from_json<T>) {
                val = tag_invoke(from_json_tag{}, std::type_identity<T>{}, jv);
            } else if constexpr (std::same_as<T, boost::json::value>) {
                val = jv;
            } else if constexpr (std::same_as<T, boost::json::object>) {
                val = expect_object(jv);
            } else if constexpr (std::same_as<T, boost::json::array>) {
                val = expect_array(jv);
            } else if constexpr (std::same_as<T, bool>) {
                if (!jv.is_bool()) throw JsonError("expected bool, got " + kind_name(jv));
                val = jv.get_bool();
            } else if constexpr (std::is_arithmetic_v<T>) {
                val = read_number<T>(jv);
            } else if constexpr (std::is_enum_v<T>) {
                val = static_cast<T>(read_number<std::underlying_type_t<T>>(jv));
            } else if constexpr (std::same_as<T, std::string>) {
                if (!jv.is_string()) throw JsonError("expected string, got " + kind_name(jv));
                const auto& str = jv.get_string();
                val.assign(str.data(), str.size());
            } else if constexpr (is_std_optional<T>::value) {
                using V = typename T::value_type;
                if (jv.is_null()) {
                    val.reset();
                } else if (val.has_value()) {
                    from_json_into(jv, *val);
                } else {
                    val.emplace(from_json_new<V>(jv));
                }
            } else if constexpr (is_unique_ptr<T>::value) {
                using V = typename T::element_type;
                static_assert(!std::is_polymorphic_v<V>,
                              "saves: unique_ptr to a polymorphic type is not supported");
                if (jv.is_null()) {
                    val.reset();
                } else if (val) {
                    from_json_into(jv, *val);
                } else {
                    val = std::make_unique<V>(from_json_new<V>(jv));
                }
            } else if constexpr (is_std_vector<T>::value) {
                using V = typename T::value_type;
                const auto& arr = expect_array(jv);
                val.clear();
                val.reserve(arr.size());
                for (std::size_t i = 0; i < arr.size(); ++i) val.push_back(read_element<V>(arr, i));
            } else if constexpr (is_std_array<T>::value) {
                const auto& arr = expect_array_of_size(jv, val.size());
                for (std::size_t i = 0; i < arr.size(); ++i) {
                    try {
                        from_json_into(arr[i], val[i]);
                    } catch (JsonError& e) {
                        e.prepend_index(i);
                        throw;
                    }
                }
            } else if constexpr (is_std_pair<T>::value) {
                const auto& arr = expect_array_of_size(jv, 2);
                try {
                    from_json_into(arr[0], val.first);
                } catch (JsonError& e) {
                    e.prepend_index(0);
                    throw;
                }
                try {
                    from_json_into(arr[1], val.second);
                } catch (JsonError& e) {
                    e.prepend_index(1);
                    throw;
                }
            } else if constexpr (is_string_map<T>::value) {
                using M = typename T::mapped_type;
                const auto& obj = expect_object(jv);
                val.clear();
                for (const auto& kv : obj) {
                    try {
                        auto item = from_json_new<M>(kv.value());
                        val.emplace(std::string(kv.key().data(), kv.key().size()), std::move(item));
                    } catch (JsonError& e) {
                        e.prepend_key(std::string_view(kv.key().data(), kv.key().size()));
                        throw;
                    }
                }
            } else if constexpr (std::is_class_v<T>) {
                static_assert(!std::is_polymorphic_v<T>,
                              "saves: polymorphic types are not supported; provide a tag_invoke overload");
                members_from_json(expect_object(jv), val);
            } else {
                static_assert(dependent_false_v<T>, "saves: this type can't be read from JSON");
            }
        }

        template<typename T>
        T from_json_new(const boost::json::value& jv) {
            static_assert(!std::is_reference_v<T>, "saves: cannot construct a reference from JSON");

            if constexpr (!std::same_as<T, std::remove_cv_t<T>>) {
                return from_json_new<std::remove_cv_t<T>>(jv);
            } else if constexpr (has_custom_from_json<T>) {
                return tag_invoke(from_json_tag{}, std::type_identity<T>{}, jv);
            } else if constexpr (is_std_array<T>::value) {
                using V = typename T::value_type;
                constexpr std::size_t N = std::tuple_size_v<T>;
                const auto& arr = expect_array_of_size(jv, N);
                return [&]<std::size_t... I>(std::index_sequence<I...>) {
                    return T{read_element<V>(arr, I)...};
                }(std::make_index_sequence<N>{});
            } else if constexpr (is_std_pair<T>::value) {
                const auto& arr = expect_array_of_size(jv, 2);
                return T{read_element<typename T::first_type>(arr, 0),
                         read_element<typename T::second_type>(arr, 1)};
            } else if constexpr (std::default_initializable<T>) {
                T out{};
                from_json_into(jv, out);
                return out;
            } else if constexpr (std::is_aggregate_v<T>) {
                return object_to_new<T>(expect_object(jv));
            } else {
                static_assert(dependent_false_v<T>,
                              "saves: type has no default constructor and is not an aggregate; "
                              "provide a tag_invoke(from_json_tag, ...) overload");
            }
        }
    } // namespace detail

    template<typename T>
    boost::json::value encode(const T& value) {
        return detail::to_json(value);
    }

    template<typename T>
    T decode(const boost::json::value& jv) {
        return detail::from_json_new<T>(jv);
    }

    template<typename T>
    T decode_field(const boost::json::value& jv, std::string_view name) {
        return detail::read_member<T>(detail::expect_object(jv), name);
    }

    // Reads jv into an existing value: a field the JSON leaves out keeps what it had (so
    // a file written before a field was added still loads). Throws JsonError naming the
    // path of what doesn't fit ("ship.health: expected number").
    template<typename T>
    void decode_into(const boost::json::value& jv, T& value) {
        detail::from_json_into(jv, value);
    }

    // JSON as text: indented for files people may read, else on one line
    inline std::string to_text(const boost::json::value& jv, const bool pretty = true) {
        if (!pretty) return boost::json::serialize(jv);
        std::string text;
        detail::pretty_print(text, jv);
        text.push_back('\n');
        return text;
    }

} // namespace ms::engine::saves

#endif // METEORSHIP_SERIALIZATION_H
