#ifndef METEORSHIP_PARTS_H
#define METEORSHIP_PARTS_H

// State that isn't an entity, saved under names: each part is a live value, or a getter
// and a setter for state behind a class's own functions. List them once; save() writes
// every part as it is then (<< of Archive.h), load() reads them back (>>).
//
//   saves::Parts parts;
//   parts.add("stats", stats);              // a reflected struct, a number, a map...
//   parts.add("waves", [&] { return waves.progress(); },
//             [&](const Progress& saved) { waves.resume(saved); });
//
//   file["parts"] = parts.save();
//   parts.load(file["parts"].as_object());
//
// load() goes in the order the parts were added (so a part another one needs comes
// first). A part the JSON leaves out keeps what it has, and so does one that doesn't fit
// (logged with its path, "stats.kills: expected number"); the others still load.

#include <functional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <boost/json.hpp>

#include "engine/Core/Log.h"
#include "engine/Saves/Archive.h"

namespace ms::engine::saves {
    class Parts {
        struct Part {
            std::string name;
            std::function<void(Writer&)> save;
            std::function<void(const Reader&)> load;
        };
        std::vector<Part> parts;

    public:
        // saved and read back as it is; `value` must outlive the list
        template<typename T>
        Parts& add(std::string name, T& value) {
            parts.push_back({name, [&value, name](Writer& out) { out[name] << value; },
                             [&value, name](const Reader& in) {
                                 T read = value; // all of it or nothing
                                 in[name] >> read;
                                 value = std::move(read);
                             }});
            return *this;
        }

        // saved as get() gives it; set(saved) gets it back (what get() gives now, with
        // what the JSON has on top), and isn't called when the JSON leaves the part out
        template<typename Get, typename Set>
        Parts& add(std::string name, Get get, Set set) {
            using T = std::remove_cvref_t<std::invoke_result_t<Get&>>;
            parts.push_back({name, [get, name](Writer& out) mutable { out[name] << get(); },
                             [get, set, name](const Reader& in) mutable {
                                 if (!in[name]) return;
                                 T read = get();
                                 in[name] >> read;
                                 set(std::as_const(read));
                             }});
            return *this;
        }

        [[nodiscard]] boost::json::object save() const {
            Writer out;
            for (const auto& part : parts) part.save(out);
            return std::move(out).json();
        }

        void load(const boost::json::object& json) const {
            const Reader in(json);
            for (const auto& part : parts) {
                try {
                    part.load(in);
                } catch (const JsonError& error) {
                    log::error("A saved '{}' doesn't fit, so it is left as it was: {}", part.name, error.what());
                }
            }
        }

        [[nodiscard]] std::size_t size() const { return parts.size(); }
    };
}

#endif //METEORSHIP_PARTS_H
