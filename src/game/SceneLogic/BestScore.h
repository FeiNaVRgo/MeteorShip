#ifndef METEORSHIP_BESTSCORE_H
#define METEORSHIP_BESTSCORE_H

// The best score of all runs, in <save dir>/saves/best_score.json.

#include <cstdint>
#include <filesystem>

#include <boost/json.hpp>

#include "engine/Utility/FileIO.h"
#include "engine/Utility/Json.h"
#include "engine/Utility/Log.h"

namespace ms::scene_logic {
    class BestScore {
        std::filesystem::path file;
        int best = 0;

    public:
        // savesFolder empty: nothing is read or written
        explicit BestScore(const std::filesystem::path& savesFolder)
            : file(savesFolder.empty() ? std::filesystem::path{} : savesFolder / "best_score.json") {}

        void load() {
            best = 0;
            if (file.empty() || !std::filesystem::exists(file)) return; // no best score yet
            try {
                const auto object = engine::utility::json::readObjectFile(file, "best score");
                best = engine::utility::json::Reader(object, file.string()).required<int>("best_score");
            } catch (const std::exception& error) {
                engine::logging::warn("Could not read {}: {}", file.string(), error.what());
            }
        }

        // true (and saved) when score beats the best so far
        bool submit(const int score) {
            if (score <= best) return false;
            best = score;
            if (!file.empty() &&
                !engine::utility::writeTextFile(file, boost::json::serialize(boost::json::object{{"best_score", best}}) + '\n')) {
                engine::logging::warn("Could not write {}", file.string());
            }
            return true;
        }

        [[nodiscard]] int get() const { return best; }
    };
}

#endif //METEORSHIP_BESTSCORE_H
