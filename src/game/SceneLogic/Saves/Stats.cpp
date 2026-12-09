#include "game/SceneLogic/Saves/Stats.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>

#include "game/SceneLogic/Saves/Profiles.h"

namespace ms::scene_logic::saves {
    std::string counterKey(const std::string_view name, const std::string_view id) {
        std::string key(name);
        if (!id.empty()) {
            key += '.';
            key += id;
        }
        return key;
    }

    int counterValue(const Counters& counters, const std::string_view key) {
        const auto found = counters.find(std::string(key));
        return found == counters.end() ? 0 : found->second;
    }

    void addCounter(Counters& counters, const std::string_view key, const int amount) {
        if (amount <= 0 || key.empty()) return;
        auto& value = counters[std::string(key)];
        // a counter stops at the largest int instead of wrapping round to negative
        value = value > std::numeric_limits<int>::max() - amount ? std::numeric_limits<int>::max() : value + amount;
    }

    void raiseCounter(Counters& counters, const std::string_view key, const int value) {
        if (key.empty()) return;
        auto& current = counters[std::string(key)];
        current = std::max(current, value);
    }

    std::vector<std::pair<std::string, int>> countsOf(const Counters& counters, const std::string_view name) {
        std::vector<std::pair<std::string, int>> counts;
        const std::string prefix = std::string(name) + '.';
        // the map is sorted, so everything with the prefix sits together
        for (auto it = counters.lower_bound(prefix); it != counters.end() && it->first.starts_with(prefix); ++it) {
            if (it->second > 0 && it->first.size() > prefix.size()) counts.emplace_back(it->first.substr(prefix.size()), it->second);
        }
        std::ranges::stable_sort(counts, [](const auto& a, const auto& b) { return a.second > b.second; });
        return counts;
    }

    void recordRunLost(ProfileData& profile, RunRecord record) {
        auto& counters = profile.counters;
        profile.bestScore = std::max(profile.bestScore, record.score);
        profile.bestWave = std::max(profile.bestWave, record.wave);
        ++profile.runsLost;
        if (record.lostTo.empty()) record.lostTo = UnknownCause;
        if (record.endedAt.empty()) record.endedAt = nowText();

        addCounter(counters, counter::Deaths);
        addCounter(counters, counterKey(counter::KilledBy, record.lostTo));
        if (!record.pilot.empty()) {
            addCounter(counters, counterKey(counter::Deaths, record.pilot));
            raiseCounter(counters, counterKey(counter::BestWave, record.pilot), record.wave);
            raiseCounter(counters, counterKey(counter::BestScore, record.pilot), record.score);
        }
        raiseCounter(counters, counter::BestKills, record.kills);
        raiseCounter(counters, counter::LongestRun, static_cast<int>(std::floor(std::max(0.f, record.time))));

        profile.history.push_back(std::move(record));
        if (profile.history.size() > HistoryLength) {
            profile.history.erase(profile.history.begin(),
                                  std::next(profile.history.begin(), static_cast<std::ptrdiff_t>(profile.history.size() - HistoryLength)));
        }
    }
}
