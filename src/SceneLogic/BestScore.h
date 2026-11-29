#ifndef METEORSHIP_BESTSCORE_H
#define METEORSHIP_BESTSCORE_H

// The best score of all runs, in <save dir>/saves/best_score.json.

#include <cstdint>
#include <filesystem>

#include <boost/json.hpp>

#include "Utility/FileIO.h"
#include "Utility/Json.h"
#include "Utility/Log.h"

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
                const auto object = utility::json::readObjectFile(file, "best score");
                best = utility::json::Reader(object, file.string()).required<int>("best_score");
            } catch (const std::exception& error) {
                logging::warn("Could not read {}: {}", file.string(), error.what());
            }
        }

        // true (and saved) when score beats the best so far
        bool submit(const int score) {
            if (score <= best) return false;
            best = score;
            if (!file.empty() &&
                !utility::writeTextFile(file, boost::json::serialize(boost::json::object{{"best_score", best}}) + '\n')) {
                logging::warn("Could not write {}", file.string());
            }
            return true;
        }

        [[nodiscard]] int get() const { return best; }
    };
}

#endif //METEORSHIP_BESTSCORE_H
