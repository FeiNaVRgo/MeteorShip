// Structs read from JSON by their fields (json::readFields): names, defaults, every mark and
// its message, nested structs and base classes; the types definition files write their own way
// (DefinitionJson.h); and what a ship's file gives.

#include "TestFramework.h"

#include <optional>
#include <string>
#include <vector>

#include <boost/json.hpp>
#include <SFML/Graphics/Color.hpp>
#include <SFML/System/Vector2.hpp>

#include "engine/Files/DataPath.h"
#include "engine/Files/JsonFields.h"
#include "game/Content/DefinitionJson.h"
#include "game/Content/DefinitionLoader.h"
#include "game/Inventory/Pickup.h"
#include "game/Inventory/Turret.h"

using namespace ms;
namespace json = engine::files::json;

namespace {
    enum class Aim { Nearest, LeastHealth };

    struct Plain {
        float maxSpeed = 5.f;
        bool autoFire = true;
        std::string name = "none";
        int count = 2;
        Aim aim = Aim::Nearest;
        std::optional<int> uses;
        std::vector<std::string> spells{"old"};
        sf::Vector2f offset{1.f, 1.f};
        std::optional<sf::Color> color;
    };

    struct Marked {
        MS_JSON_REQUIRED std::string id;
        MS_JSON_NAME("radius") MS_JSON_NOT_NEGATIVE float pickupRadius = 30.f;
        MS_JSON_ABOVE_ZERO float scale = 1.f;
        MS_JSON_CLAMPED(0, 4) float glow = 0.f;
        MS_JSON_NOT_NEGATIVE MS_JSON_CLAMPED(0, 100) int score = 10;
        MS_JSON_CLAMPED(0, 1) std::optional<float> chance;
        MS_JSON_NOT_NEGATIVE std::optional<int> uses;
        MS_JSON_HIDDEN float spin = 90.f;
        MS_JSON_HIDDEN void (*act)() = nullptr; // JSON has no such thing
    };

    struct Inner {
        int least = 1;
        int most = 9;
    };
    struct Outer : Inner {
        int middle = 5;
        Inner range{.least = 3};
    };

    // readFields<T> of that object, in a file called "test"
    template<typename T>
    T read(const std::string& text, T values = {}) {
        const auto value = boost::json::parse(text);
        return json::readFields(json::Reader(value.as_object(), "test"), std::move(values));
    }

    // what reading it complains about; empty when it doesn't
    template<typename T>
    std::string complaint(const std::string& text) {
        try {
            (void)read<T>(text);
        } catch (const std::exception& error) {
            return error.what();
        }
        return {};
    }

    template<typename T>
    T decoded(const std::string& text) { return json::as<T>(boost::json::parse(text), "field", "test"); }
}

TEST(fields_are_read_by_their_names_and_keep_what_is_left_out) {
    const auto all = read<Plain>(R"({"max_speed": 7, "auto_fire": false, "name": "x", "count": 4, "aim": "least_health",
                                     "uses": 3, "spells": ["a", "b"], "offset": [2, 3], "color": "#010203", "other": {}})");
    CHECK(all.maxSpeed == 7.f && !all.autoFire && all.name == "x" && all.count == 4 && all.aim == Aim::LeastHealth);
    CHECK(all.uses == 3 && all.spells == std::vector<std::string>({"a", "b"}) && all.offset == sf::Vector2f(2.f, 3.f));
    CHECK(all.color == sf::Color(1, 2, 3));

    const auto none = read<Plain>("{}");
    CHECK(none.maxSpeed == 5.f && none.autoFire && none.name == "none" && none.spells.size() == 1 && !none.uses && !none.color);
    // other defaults than the struct's own
    const auto given = read("{\"count\": 1}", Plain{.maxSpeed = 8.f, .uses = 6});
    CHECK(given.maxSpeed == 8.f && given.uses == 6 && given.count == 1);

    CHECK(complaint<Plain>("{\"max_speed\": \"fast\"}") == "'max_speed' must be a number in test");
    CHECK(complaint<Plain>("{\"count\": 1.5}").starts_with("'count' "));
    CHECK(complaint<Plain>("{\"aim\": \"left\"}") == "unknown aim 'left' (use nearest, least_health) in test");
    CHECK(complaint<Plain>("{\"uses\": \"x\"}") == "'uses' must be a whole number in test");
}

TEST(marks_say_how_a_field_is_read) {
    CHECK(complaint<Marked>("{}") == "missing 'id' in test");
    const auto plain = read<Marked>(R"({"id": "a"})");
    CHECK(plain.pickupRadius == 30.f && plain.score == 10 && !plain.chance);

    CHECK(read<Marked>(R"({"id": "a", "radius": 0})").pickupRadius == 0.f); // by its name in the file
    CHECK(read<Marked>(R"({"id": "a", "pickup_radius": 5})").pickupRadius == 30.f);
    CHECK(complaint<Marked>(R"({"id": "a", "radius": -1})") == "'radius' must not be negative in test");
    CHECK(complaint<Marked>(R"({"id": "a", "scale": 0})") == "'scale' must be greater than zero in test");
    CHECK(complaint<Marked>(R"({"id": "a", "scale": 0.5})").empty());

    CHECK(read<Marked>(R"({"id": "a", "glow": 9})").glow == 4.f && read<Marked>(R"({"id": "a", "glow": -2})").glow == 0.f);
    // both: below zero is refused, too much is brought down
    CHECK(complaint<Marked>(R"({"id": "a", "score": -1})") == "'score' must not be negative in test");
    CHECK(read<Marked>(R"({"id": "a", "score": 5000})").score == 100);
    // an optional is limited once the file gives it
    CHECK(read<Marked>(R"({"id": "a", "chance": 3})").chance == 1.f);
    CHECK(complaint<Marked>(R"({"id": "a", "uses": -1})") == "'uses' must not be negative in test");

    CHECK(read<Marked>(R"({"id": "a", "spin": 5, "act": 5})").spin == 90.f); // hidden: not looked at
}

TEST(nested_structs_and_base_classes_are_read_too) {
    const auto all = read<Outer>(R"({"least": 2, "middle": 6, "range": {"most": 7}})");
    CHECK(all.least == 2 && all.most == 9 && all.middle == 6);
    CHECK(all.range.least == 3 && all.range.most == 7); // what it had before stays
    CHECK(read<Outer>("{}").range.least == 3);
    CHECK(complaint<Outer>(R"({"range": 5})") == "'range' must be an object in test");
    CHECK(complaint<Outer>(R"({"range": {"most": "x"}})") == "'most' must be a whole number in test");
}

TEST(definition_files_types_are_read_as_they_write_them) {
    using engine::graphics::Light;
    const auto light = decoded<Light>(R"({"color": [1, 2, 3], "radius": 40, "flicker": 0.5, "fade": "linear", "duration": 9})");
    CHECK(light.color == sf::Color(1, 2, 3) && light.radius == 40.f && light.flicker == 0.5f && light.intensity == 1.f);
    CHECK(light.fade == engine::graphics::LightFade::Linear && light.duration == 0.f); // how long it lasts isn't a file's
    CHECK(decoded<Light>("false").radius == 0.f);
    CHECK_THROWS(decoded<Light>("true"));
    CHECK_THROWS(decoded<Light>(R"({"radius": -1})"));

    const auto bar = decoded<combat::HealthBar>(R"({"width": 80, "low_below": 3, "low_color": "#000001"})");
    CHECK(bar.visible && bar.width == 80.f && bar.height == 3.f && bar.lowBelow == 1.f && bar.lowColor == sf::Color(0, 0, 1));
    CHECK(!decoded<combat::HealthBar>("false").visible);
    CHECK_THROWS(decoded<combat::HealthBar>("true"));
    CHECK_THROWS(decoded<combat::HealthBar>(R"({"width": 0})"));

    const auto resistances = decoded<combat::Resistances>(R"({"fire": 0.5, "explosion": 0})");
    CHECK(resistances.factorFor(combat::DamageType::Fire) == 0.5f && resistances.factorFor(combat::DamageType::Explosion) == 0.f);
    CHECK_THROWS(decoded<combat::Resistances>(R"({"fire": -1})"));
    CHECK_THROWS(decoded<combat::Resistances>(R"({"mud": 1})"));

    using content::SpawnTiers;
    CHECK(decoded<SpawnTiers>("false").never && !decoded<SpawnTiers>("true").never);
    const auto spawn = decoded<SpawnTiers>(R"({"tiers": [1, 2], "weights": [1, 0.5]})");
    CHECK(spawn.weightAt(2) == 0.5f && spawn.weightAt(0) == 0.f);
    CHECK(decoded<SpawnTiers>(R"({"tiers": []})").never);
    CHECK_THROWS(decoded<SpawnTiers>(R"({"tiers": [9]})"));
    CHECK_THROWS(decoded<SpawnTiers>(R"({"tiers": [1, 2], "weights": [1]})"));
}

TEST(the_games_structs_are_read_by_the_names_the_files_use) {
    const auto stats = read<inventory::TurretStats>(R"({"shuffle": true, "spells_per_cast": 2, "cast_delay": 0.1, "recharge_time": 0.2,
        "mana_max": 30, "mana_charge_speed": 40, "capacity": 5, "spread": 6, "speed_multiplier": 0.5})");
    CHECK(stats.shuffle && stats.spellsPerCast == 2 && stats.castDelay == 0.1f && stats.rechargeTime == 0.2f);
    CHECK(stats.manaMax == 30.f && stats.manaChargeSpeed == 40.f && stats.capacity == 5 && stats.spread == 6.f && stats.speedMultiplier == 0.5f);

    const auto pickups = read<inventory::PickupTuning>(R"({"radius": 1, "blink_time": 2, "magnet_radius": 3, "magnet_speed": 4,
        "interact_radius": 5, "throw_speed": 6, "spin_speed": 7, "glide_drag": 8})");
    CHECK(pickups.pickupRadius == 1.f && pickups.blinkTime == 2.f && pickups.magnetRadius == 3.f && pickups.magnetSpeed == 4.f);
    CHECK(pickups.interactRadius == 5.f && pickups.throwSpeed == 6.f);
    CHECK(pickups.spinSpeed == inventory::PickupTuning{}.spinSpeed && pickups.glideDrag == inventory::PickupTuning{}.glideDrag);

    const auto spell = read<inventory::ProjectileStats>(R"({"uses": 3, "trigger": "timer", "timer_life_time": 1, "piercing": true,
        "damage_type": "fire", "crit_chance_bonus": 7})");
    CHECK(spell.uses == 3 && spell.triggerType == inventory::TriggerType::Timer && spell.Piercing && spell.critChanceBonus == 7.f);
    CHECK(spell.damageType == combat::DamageType::Fire && !spell.damage);
    CHECK(complaint<inventory::ProjectileStats>(R"({"uses": -1})") == "'uses' must not be negative in test");
}

TEST(a_ships_file_is_read_without_its_scripts) {
    engine::files::initDataRoot();
    const auto ship = content::readShip(engine::files::dataPath("tests/data/ships/tinted.json"));
    CHECK(ship.name == "Tinted" && ship.color == sf::Color(16, 32, 48)); // "#rrggbb", as everywhere
    CHECK(ship.glow == 4.f && !ship.light && ship.health == 80.f && ship.handling.maxSpeed == 250.f);
    CHECK(ship.turretMounts.size() == 2 && ship.pickups.pickupRadius == 44.f);
    // what it leaves out is a ship's, not an enemy's
    CHECK(ship.sprite == "JetFighter-Var3-Spritesheet" && ship.drag == 1.2f && ship.handling.thrust == ship::Player{}.thrust);
    CHECK(!ship.handling.controller && !ship.onDamage && !ship.effects); // its Lua parts are left alone
    CHECK_THROWS(content::readShip(engine::files::dataPath("tests/data/ships/no_such_ship.json")));
}
