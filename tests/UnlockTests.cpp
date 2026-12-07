// Unlocks: what a save file has unlocked and found, unlocking through Profiles (written,
// announced), unlock rules run against a save file, the shop leaving locked things out,
// and the shipped locks each having a rule.

#include "TestFramework.h"

#include <filesystem>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <sol/sol.hpp>

#include "engine/Scripting/ScriptManager.h"
#include "engine/Utility/AssetManager.h"
#include "engine/Utility/DataPath.h"
#include "engine/Utility/Json.h"
#include "engine/Utility/Random.h"
#include "game/Content/DefinitionLoader.h"
#include "game/SceneLogic/Saves/Profiles.h"
#include "game/SceneLogic/Saves/Unlocks.h"
#include "game/SceneLogic/Shop.h"
#include "game/Scripting/PilotRegistry.h"
#include "game/Scripting/Pilots.h"
#include "game/Scripting/UnlockRegistry.h"
#include "game/Scripting/Unlocks.h"

using namespace ms;
using scene_logic::saves::Profiles;
using scene_logic::saves::ProfileData;

namespace {
    struct TempFolder {
        std::filesystem::path path;
        TempFolder() {
            std::random_device device;
            path = std::filesystem::temp_directory_path() / ("meteorship-unlock-test-" + std::to_string(device()));
            std::filesystem::create_directories(path);
        }
        ~TempFolder() {
            std::error_code ignore;
            std::filesystem::remove_all(path, ignore);
        }
        TempFolder(const TempFolder&) = delete;
        TempFolder& operator=(const TempFolder&) = delete;
    };

    // what the rules use of a SaveFile (the game binds all of it in lua_save_bindings.cpp)
    void bindSaveFile(sol::state& lua) {
        scripting::installUnlockRegistry(lua);
        lua.new_usertype<scripting::SaveFileRef>("SaveFile", sol::no_constructor,
            "best_wave", sol::readonly_property([](const scripting::SaveFileRef& save) { return save.get().bestWave; }),
            "counter", [](const scripting::SaveFileRef& save, const std::string& name) {
                const auto found = save.get().counters.find(name);
                return found == save.get().counters.end() ? 0 : found->second;
            });
    }
}

TEST(a_save_file_keeps_what_it_unlocked_and_found) {
    ProfileData profile;
    using namespace scene_logic::saves;
    CHECK(!hasUnlocked(profile, SpellKind, "arc_lance"));
    CHECK(unlock(profile, SpellKind, "arc_lance"));
    CHECK(!unlock(profile, SpellKind, "arc_lance")); // only once
    CHECK(!unlock(profile, "weapon", "arc_lance"));  // no such kind
    CHECK(hasUnlocked(profile, SpellKind, "arc_lance") && !hasUnlocked(profile, TurretKind, "arc_lance"));
    CHECK(markFound(profile, PilotKind, "rook") && !markFound(profile, PilotKind, "rook"));
    CHECK(hasFound(profile, PilotKind, "rook"));

    // open from the start, no save file, or unlocked: available
    CHECK(isAvailable(&profile, SpellKind, "ember_dart", ""));
    CHECK(isAvailable(nullptr, SpellKind, "sweeper", "Clear wave 10"));
    CHECK(isAvailable(&profile, SpellKind, "arc_lance", "a hint"));
    CHECK(!isAvailable(&profile, TurretKind, "sweeper", "Clear wave 10"));
}

TEST(unlocking_writes_the_save_file_and_is_news_once) {
    const TempFolder folder;
    Profiles profiles(folder.path / "saves", folder.path / "backups");
    profiles.create(2);
    CHECK(profiles.unlock(2, "pilot", "vex"));
    CHECK(!profiles.unlock(2, "pilot", "vex"));
    CHECK(!profiles.unlock(0, "pilot", "vex")); // no save file there
    const auto news = profiles.takeNews();
    CHECK(news.size() == 1 && news[0].profile == 2 && news[0].kind == "pilot" && news[0].id == "vex");
    CHECK(profiles.takeNews().empty());

    Profiles again(folder.path / "saves", folder.path / "backups");
    again.load();
    CHECK(again.at(2) && scene_logic::saves::hasUnlocked(*again.at(2), "pilot", "vex"));
}

TEST(unlock_rules_unlock_what_is_earned) {
    const TempFolder folder;
    Profiles profiles(folder.path / "saves", folder.path / "backups");
    auto& profile = profiles.create(0);
    sol::state lua;
    lua.open_libraries(sol::lib::base, sol::lib::string);
    bindSaveFile(lua);
    CHECK(lua.safe_script(R"lua(
        unlocks.rule("pilot", "vex", function(save) return save.best_wave >= 5 end)
        unlocks.rule("spell", "seeker", function(save) return save:counter("kills.gunship") >= 2 end)
        unlocks.rule("turret", "broken", function(save) error("on purpose") end)
    )lua", sol::script_pass_on_error).valid());
    CHECK(!lua.safe_script("unlocks.rule('weapon', 'x', function() end)", sol::script_pass_on_error).valid());
    CHECK(!lua.safe_script("unlocks.rule('spell', 'x', 5)", sol::script_pass_on_error).valid());

    CHECK(scripting::checkUnlocks(lua, profiles, 0) == 0); // nothing earned yet; the broken rule is logged
    profile.counters["kills.gunship"] = 2;
    CHECK(scripting::checkUnlocks(lua, profiles, 0) == 1);
    profile.bestWave = 5;
    CHECK(scripting::checkUnlocks(lua, profiles, 0) == 1);
    CHECK(scripting::checkUnlocks(lua, profiles, 0) == 0); // what is unlocked isn't asked again
    CHECK(scene_logic::saves::hasUnlocked(profile, "spell", "seeker") && scene_logic::saves::hasUnlocked(profile, "pilot", "vex"));
    CHECK(profiles.takeNews().size() == 2);
    CHECK(scripting::checkUnlocks(lua, profiles, 4) == 0); // no save file there
}

TEST(the_shop_leaves_out_what_isnt_available) {
    using scene_logic::ShopItemKind;
    scene_logic::Shop shop;
    shop.setCatalog({{ShopItemKind::Spell, "a", "A", 10}, {ShopItemKind::Spell, "locked", "L", 10},
                     {ShopItemKind::Turret, "t", "T", 50}});
    shop.setAvailable([](ShopItemKind, const std::string& id) { return id != "locked"; });
    engine::utility::Random random(9);
    for (int visit = 0; visit < 20; ++visit) {
        shop.open(random.engine());
        CHECK(shop.getOffers().size() == 2);
        for (const auto& offer : shop.getOffers()) CHECK(offer.item.id != "locked");
    }
    // the picker's choices too
    shop.setPicker([](std::size_t) {
        return std::vector<std::pair<ShopItemKind, std::string>>{{ShopItemKind::Spell, "locked"}, {ShopItemKind::Spell, "a"}};
    });
    shop.open(random.engine());
    CHECK(shop.getOffers().size() == 1 && shop.getOffers()[0].item.id == "a");
}

TEST(shipped_locks_each_have_an_unlock_rule) {
    engine::utility::initDataRoot();
    engine::scripting::ScriptManager scripts;
    scripting::installPilotRegistry(scripts.state());
    scripting::installUnlockRegistry(scripts.state());
    engine::utility::AssetManager assets;
    const content::DefinitionLoader loader{scripts, assets};
    (void)loader.loadPilots();
    loader.loadUnlockRules();

    std::set<std::pair<std::string, std::string>> rules;
    const sol::table defined = scripts.state()["unlocks"]["rules"];
    for (const auto& [key, rule] : defined) {
        const sol::table table = rule.as<sol::table>();
        rules.emplace(table.get<std::string>("kind"), table.get<std::string>("id"));
    }
    CHECK(!rules.empty());

    // every locked thing can be unlocked, and every rule unlocks something locked
    std::set<std::pair<std::string, std::string>> locked;
    for (const auto& pilot : scripting::listPilots(scripts.state())) {
        if (!pilot.locked.empty()) locked.emplace("pilot", pilot.id);
    }
    for (const auto& [folder, kind] : {std::pair{"spells", "spell"}, std::pair{"turrets", "turret"}}) {
        for (const auto& file : std::filesystem::directory_iterator(engine::utility::dataPath(std::string("assets/entities/") + folder))) {
            const auto object = engine::utility::json::readObjectFile(file.path(), "definition");
            const engine::utility::json::Reader reader(object, file.path().string());
            if (!reader.get<std::string>("locked", {}).empty()) locked.emplace(kind, reader.required<std::string>("id"));
            // a kit item can't be locked: kits are given whatever their locks
            if (reader.get("starting", false)) CHECK(reader.get<std::string>("locked", {}).empty());
        }
    }
    CHECK(!locked.contains({"pilot", "rook"})); // someone has to be flyable from the start
    CHECK(locked == rules);

    // nothing a starting kit holds is locked: a pilot's loadout, and the spells in its turrets
    std::set<std::string> kitTurrets{"pulse_turret"}; // the "starting" one, for pilots without a loadout
    std::set<std::string> kitSpells;
    for (const auto& pilot : scripting::listPilots(scripts.state())) {
        for (const auto& id : pilot.turrets.value_or(std::vector<std::string>{})) kitTurrets.insert(id);
        for (const auto& id : pilot.spells.value_or(std::vector<std::string>{})) kitSpells.insert(id);
    }
    for (const auto& turret : kitTurrets) {
        CHECK(!locked.contains({"turret", turret}));
        const auto object = engine::utility::json::readObjectFile(
            engine::utility::dataPath("assets/entities/turrets/" + turret + ".json"), "turret");
        for (const auto& spell : engine::utility::json::Reader(object, turret).get<std::vector<std::string>>("spells", {})) {
            kitSpells.insert(spell);
        }
    }
    for (const auto& spell : kitSpells) CHECK(!locked.contains({"spell", spell}));
}
