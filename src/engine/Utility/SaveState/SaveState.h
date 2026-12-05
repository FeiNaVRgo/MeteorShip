#ifndef METEORSHIP_SAVESTATE_H
#define METEORSHIP_SAVESTATE_H

// A key -> value store saved as one JSON file. Values are converted with
// Serialization.h; bind() keeps a live object in sync with its key.

#include <expected>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/Utility/FileIO.h"
#include "engine/Utility/SaveState/Serialization.h"

namespace ms::engine::utility::savestate {
    class SaveState {
    public:
        class EntryProxy;
        class ConstEntryProxy;

    private:
        struct Binding {
            std::function<boost::json::value()> save;
            std::function<void(const boost::json::value&)> load;
        };

        boost::json::object data_;
        std::map<std::string, Binding, std::less<>> bindings_;

        template<typename T>
        static std::expected<T, Error> convert(std::string_view key, const boost::json::value& jv) {
            try {
                return detail::from_json_new<T>(jv);
            } catch (JsonError& e) {
                e.prepend_field(key);
                return std::unexpected(std::string(e.what()));
            } catch (const std::exception& e) {
                return std::unexpected(std::string(key) + ": " + e.what());
            }
        }

        static std::expected<void, Error> load_into(std::string_view key, const Binding& b,
                                                    const boost::json::value& jv) {
            try {
                b.load(jv);
                return {};
            } catch (JsonError& e) {
                e.prepend_field(key);
                return std::unexpected(std::string(e.what()));
            } catch (const std::exception& e) {
                return std::unexpected(std::string(key) + ": " + e.what());
            }
        }

        template<typename F>
        auto with_value(std::string_view key, F&& f) const
            -> std::optional<std::invoke_result_t<F, const boost::json::value&>> {
            if (auto it = bindings_.find(key); it != bindings_.end()) {
                const boost::json::value tmp = it->second.save();
                return std::invoke(std::forward<F>(f), tmp);
            }
            if (const auto* jv = data_.if_contains(detail::to_boost_sv(key))) {
                return std::invoke(std::forward<F>(f), *jv);
            }
            return std::nullopt;
        }

    public:
        class BindingGuard {
            SaveState* state_ = nullptr;
            std::string key_;

        public:
            BindingGuard() = default;
            BindingGuard(SaveState& state, std::string key) : state_(&state), key_(std::move(key)) {}
            BindingGuard(const BindingGuard&) = delete;
            BindingGuard& operator=(const BindingGuard&) = delete;
            BindingGuard(BindingGuard&& o) noexcept
                : state_(std::exchange(o.state_, nullptr)), key_(std::move(o.key_)) {}
            BindingGuard& operator=(BindingGuard&& o) noexcept {
                if (this != &o) {
                    release();
                    state_ = std::exchange(o.state_, nullptr);
                    key_ = std::move(o.key_);
                }
                return *this;
            }
            ~BindingGuard() { release(); }

            void release() {
                if (state_) {
                    state_->unbind(key_);
                    state_ = nullptr;
                }
            }
        };

        class ConstEntryProxy {
            const SaveState& state_;
            std::string key_;

        public:
            ConstEntryProxy(const SaveState& state, std::string_view key) : state_(state), key_(key) {}

            template<typename T> T as() const { return state_.at<T>(key_); }
            template<typename T> std::expected<T, Error> get() const { return state_.get<T>(key_); }
            template<typename T> T value_or(T default_val) const {
                return state_.get_or<T>(key_, std::move(default_val));
            }
            bool exists() const { return state_.contains(key_); }
        };

        class EntryProxy {
            SaveState& state_;
            std::string key_;

        public:
            EntryProxy(SaveState& state, std::string_view key) : state_(state), key_(key) {}
            EntryProxy(const EntryProxy&) = default;
            EntryProxy& operator=(const EntryProxy&) = delete;

            template<typename T>
                requires(!std::same_as<std::remove_cvref_t<T>, EntryProxy> &&
                         !std::same_as<std::remove_cvref_t<T>, ConstEntryProxy>)
            EntryProxy& operator=(T&& value) {
                state_.set(key_, value);
                return *this;
            }

            template<typename T> T as() const { return state_.at<T>(key_); }
            template<typename T> std::expected<T, Error> get() const { return state_.get<T>(key_); }
            template<typename T> T value_or(T default_val) const {
                return state_.get_or<T>(key_, std::move(default_val));
            }
            bool exists() const { return state_.contains(key_); }
        };

        SaveState() = default;

        template<typename T>
        SaveState& set(std::string_view key, const T& value) {
            boost::json::value jv = detail::to_json(value);
            if (auto it = bindings_.find(key); it != bindings_.end()) {
                if (auto r = load_into(key, it->second, jv); !r) {
                    throw std::runtime_error("SaveState: " + r.error());
                }
                return *this;
            }
            data_.insert_or_assign(detail::to_boost_sv(key), std::move(jv));
            return *this;
        }

        template<typename T, typename... Args>
        SaveState& emplace(std::string_view key, Args&&... args) {
            return set<T>(key, T(std::forward<Args>(args)...));
        }

        template<typename T>
        std::expected<T, Error> get(std::string_view key) const {
            auto result = with_value(key, [&](const boost::json::value& jv) { return convert<T>(key, jv); });
            if (!result) return std::unexpected("missing key: " + std::string(key));
            return std::move(*result);
        }

        template<typename T>
        T at(std::string_view key) const {
            auto r = get<T>(key);
            if (!r) throw std::runtime_error("SaveState: " + r.error());
            return std::move(*r);
        }

        template<typename T>
        T get_or(std::string_view key, T default_value) const {
            if (auto r = get<T>(key)) return std::move(*r);
            return default_value;
        }

        template<typename T, typename Func>
            requires std::invocable<Func, T&>
        std::expected<void, Error> modify(std::string_view key, Func&& fn) {
            auto current = get<T>(key);
            if (!current) return std::unexpected(std::move(current.error()));
            std::invoke(std::forward<Func>(fn), *current);
            set(key, *current);
            return {};
        }

        EntryProxy operator[](std::string_view key) { return EntryProxy(*this, key); }
        ConstEntryProxy operator[](std::string_view key) const { return ConstEntryProxy(*this, key); }

        template<typename T>
        [[nodiscard]] std::expected<void, Error> bind(std::string_view key, T& target) {
            static_assert(!std::is_const_v<T>, "SaveState::bind needs a mutable object");

            Binding b{
                [&target] { return detail::to_json(target); },
                [&target](const boost::json::value& jv) { detail::from_json_into(jv, target); },
            };

            std::optional<boost::json::value> existing;
            if (auto it = bindings_.find(key); it != bindings_.end()) {
                existing = it->second.save();
            } else if (const auto* jv = data_.if_contains(detail::to_boost_sv(key))) {
                existing = *jv;
            }
            if (existing) {
                if (auto r = load_into(key, b, *existing); !r) return r;
            }

            bindings_.insert_or_assign(std::string(key), std::move(b));
            return {};
        }

        template<typename T>
        [[nodiscard]] std::expected<BindingGuard, Error> bind_scoped(std::string_view key, T& target) {
            if (auto r = bind(key, target); !r) return std::unexpected(std::move(r.error()));
            return BindingGuard(*this, std::string(key));
        }

        bool unbind(std::string_view key) {
            auto it = bindings_.find(key);
            if (it == bindings_.end()) return false;
            data_.insert_or_assign(detail::to_boost_sv(key), it->second.save());
            bindings_.erase(it);
            return true;
        }

        bool is_bound(std::string_view key) const { return bindings_.contains(key); }

        bool contains(std::string_view key) const {
            return bindings_.contains(key) || data_.contains(detail::to_boost_sv(key));
        }

        bool erase(std::string_view key) {
            bool removed = data_.erase(detail::to_boost_sv(key)) > 0;
            if (auto it = bindings_.find(key); it != bindings_.end()) {
                bindings_.erase(it);
                removed = true;
            }
            return removed;
        }

        void clear() {
            data_.clear();
            bindings_.clear();
        }

        std::size_t size() const {
            std::size_t n = data_.size();
            for (const auto& kv : bindings_) {
                if (!data_.contains(detail::to_boost_sv(kv.first))) ++n;
            }
            return n;
        }
        bool empty() const { return size() == 0; }

        std::vector<std::string> keys() const {
            std::vector<std::string> result;
            result.reserve(size());
            for (const auto& kv : data_) result.emplace_back(kv.key().data(), kv.key().size());
            for (const auto& kv : bindings_) {
                if (!data_.contains(detail::to_boost_sv(kv.first))) result.push_back(kv.first);
            }
            return result;
        }

        boost::json::object to_json_object() const {
            boost::json::object root = data_;
            for (const auto& [key, b] : bindings_) {
                root.insert_or_assign(detail::to_boost_sv(key), b.save());
            }
            return root;
        }

        std::string dump(bool pretty = true) const {
            const boost::json::value root(to_json_object());
            if (!pretty) return boost::json::serialize(root);
            std::string out;
            detail::pretty_print(out, root);
            out.push_back('\n');
            return out;
        }

        std::expected<void, Error> parse(std::string_view content) {
            boost::system::error_code ec;
            boost::json::value parsed = boost::json::parse(detail::to_boost_sv(content), ec);
            if (ec) return std::unexpected("Boost.JSON parse error: " + ec.message());
            if (!parsed.is_object()) {
                return std::unexpected("Boost.JSON parse error: root element must be an object");
            }

            for (auto& kv : parsed.get_object()) {
                const std::string_view key(kv.key().data(), kv.key().size());
                if (auto it = bindings_.find(key); it != bindings_.end()) {
                    if (auto r = load_into(key, it->second, kv.value()); !r) return r;
                } else {
                    data_.insert_or_assign(kv.key(), std::move(kv.value()));
                }
            }
            return {};
        }

        std::expected<void, Error> save_to_file(const std::filesystem::path& path, bool pretty = true) const {
            if (auto error = utility::writeTextFileAtomic(path, dump(pretty))) return std::unexpected(std::move(*error));
            return {};
        }

        std::expected<void, Error> load_from_file(const std::filesystem::path& path) {
            const auto contents = utility::tryReadTextFile(path);
            if (!contents) return std::unexpected("Failed to open file for reading: " + path.string());
            return parse(*contents);
        }
    };

} // namespace ms::utility::savestate

#endif // METEORSHIP_SAVESTATE_H