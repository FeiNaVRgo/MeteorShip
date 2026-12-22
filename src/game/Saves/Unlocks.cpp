#include "game/Saves/Unlocks.h"

#include <algorithm>
#include <string>

#include "game/Inventory/ItemKind.h"

namespace ms::saves {
    namespace {
        bool listed(const std::map<std::string, std::vector<std::string>>& lists, const std::string_view kind,
                    const std::string_view id) {
            const auto found = lists.find(std::string(kind));
            return found != lists.end() && std::ranges::contains(found->second, id);
        }

        bool add(std::map<std::string, std::vector<std::string>>& lists, const std::string_view kind, const std::string_view id) {
            if (!isKnownKind(kind) || id.empty() || listed(lists, kind, id)) return false;
            lists[std::string(kind)].emplace_back(id);
            return true;
        }
    }

    bool isKnownKind(const std::string_view kind) {
        return kind == PilotKind || inventory::itemKindNamed(kind).has_value();
    }

    std::string knownKinds() { return "\"" + std::string(PilotKind) + "\", " + inventory::itemKindList("\""); }

    bool hasUnlocked(const ProfileData& profile, const std::string_view kind, const std::string_view id) {
        return listed(profile.unlocked, kind, id);
    }

    bool unlock(ProfileData& profile, const std::string_view kind, const std::string_view id) {
        return add(profile.unlocked, kind, id);
    }

    bool hasFound(const ProfileData& profile, const std::string_view kind, const std::string_view id) {
        return listed(profile.discovered, kind, id);
    }

    bool markFound(ProfileData& profile, const std::string_view kind, const std::string_view id) {
        return add(profile.discovered, kind, id);
    }

    bool isAvailable(const ProfileData* profile, const std::string_view kind, const std::string_view id,
                     const std::string_view lockedHint) {
        return lockedHint.empty() || !profile || hasUnlocked(*profile, kind, id);
    }
}
