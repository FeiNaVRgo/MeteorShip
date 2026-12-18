#ifndef METEORSHIP_ARCHIVE_H
#define METEORSHIP_ARCHIVE_H

// << and >>: values into a JSON object by key, and back, through the reflected
// encode / decode_into of Serialization.h (any aggregate, container, optional, enum).
//
//   saves::Writer out;
//   out["stats"] << stats;             // a reflected struct, as it is
//   out["shop"] << shop.state();
//   const boost::json::value file = std::move(out).json();
//
//   const saves::Reader in(file);
//   in["stats"] >> stats;              // a missing key leaves `stats` as it was
//   if (in["shop"]) in["shop"] >> shopState;
//
// A value that is there but doesn't fit throws JsonError with its path
// ("stats.kills: expected number").

#include <string>
#include <string_view>
#include <utility>

#include <boost/json.hpp>

#include "engine/Saves/Serialization.h"

namespace ms::engine::saves {
    class Writer {
        boost::json::object root_;

    public:
        // the value written under one key; writing again replaces it
        class Entry {
            boost::json::object& object_;
            std::string key_;

        public:
            Entry(boost::json::object& object, std::string key) : object_(object), key_(std::move(key)) {}

            template<typename T>
            Entry& operator<<(const T& value) {
                object_.insert_or_assign(key_, encode(value));
                return *this;
            }
        };

        [[nodiscard]] Entry operator[](const std::string_view key) { return {root_, std::string(key)}; }

        [[nodiscard]] const boost::json::object& json() const& { return root_; }
        [[nodiscard]] boost::json::object json() && { return std::move(root_); }
    };

    class Reader {
        const boost::json::object* root_ = nullptr;

    public:
        // throws JsonError when `json` isn't an object
        explicit Reader(const boost::json::value& json) : root_(&detail::expect_object(json)) {}
        explicit Reader(const boost::json::object& json) : root_(&json) {}

        // the value under one key, which may be missing
        class Entry {
            const boost::json::value* value_;
            std::string key_;

        public:
            Entry(const boost::json::value* value, const std::string_view key) : value_(value), key_(key) {}

            // reads it into `value`; a missing one leaves `value` as it was
            template<typename T>
            const Entry& operator>>(T& value) const {
                if (!value_) return *this;
                try {
                    decode_into(*value_, value);
                } catch (JsonError& error) {
                    error.prepend_field(key_);
                    throw;
                }
                return *this;
            }

            // whether the key is there
            explicit operator bool() const { return value_ != nullptr; }
        };

        [[nodiscard]] Entry operator[](const std::string_view key) const {
            return {root_->if_contains(detail::to_boost_sv(key)), key};
        }
    };
}

#endif //METEORSHIP_ARCHIVE_H
