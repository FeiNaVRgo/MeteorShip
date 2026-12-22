// What the reactor's shapes do (game/Content/ShapePower.h): which powers the closed shapes give and
// how strong (run::powersOf), what their files may say, and that the shipped ones, from
// assets/reactor and scripts/lua/reactor, do to enemies what they say.

#include "TestFramework.h"

#include <cmath>
#include <initializer_list>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "RelicShip.h"
#include "game/Inventory/ItemInfo.h"
#include "game/Run/Reactor.h"

using namespace ms;
using inventory::RelicOrigin;

namespace {
    content::ShapePower power(std::string id, const RelicOrigin origin, const int corners) {
        return {.id = std::move(id), .name = "A power", .description = "It does something.", .origin = origin, .corners = corners,
                .trait = std::make_shared<const ship::Trait>()};
    }

    run::ReactorShape shape(const RelicOrigin origin, const std::size_t corners) {
        return {.origin = origin, .corners = std::vector<run::ReactorSpot>(corners)};
    }

    // "triangle 1, square 1.5": what those shapes give of a small set of powers
    std::string given(const std::vector<run::ReactorShape>& shapes) {
        const std::vector powers{power("triangle", RelicOrigin::Fire, 3), power("square", RelicOrigin::Fire, 4),
                                 power("hexagon", RelicOrigin::Fire, 6), power("water", RelicOrigin::Water, 4)};
        std::string text;
        for (const auto& [which, strength] : run::powersOf(shapes, powers)) {
            text += (text.empty() ? "" : ", ") + which->id + " " + inventory::formatNumber(strength);
        }
        return text;
    }

    // the ship with those of the shipped powers, by their ids, each that strong
    struct Powers : test::RelicShip {
        std::vector<content::ShapePower> all = content::DefinitionLoader{scripts, assets}.loadShapePowers();

        void give(const std::initializer_list<std::pair<const char*, float>> ids) {
            std::vector<ship::NamedTrait> traits;
            for (const auto& [id, strength] : ids) {
                const auto found = std::ranges::find(all, id, &content::ShapePower::id);
                CHECK(found != all.end());
                if (found != all.end()) traits.push_back({"shape:" + found->id, found->trait, strength});
            }
            ship::runChanges(world, ship, ship::setItemTraits(ecs, ship, traits));
        }
        // it is shot down by the ship
        void shootDown(const engine::ecs::Entity enemy) {
            (void)combat::dealDamage(world, enemy, {.amount = 1000.f, .source = ship});
        }
    };
}

TEST(a_shape_gives_its_power_and_the_smaller_ones) {
    CHECK(given({}).empty());
    CHECK(given({shape(RelicOrigin::Fire, 3)}) == "triangle 1");
    CHECK(given({shape(RelicOrigin::Fire, 4)}) == "triangle 1, square 1");
    CHECK(given({shape(RelicOrigin::Fire, 6)}) == "triangle 1, square 1, hexagon 1");
    // only its own origin's; one without a power for so few corners gives none
    CHECK(given({shape(RelicOrigin::Water, 3)}).empty());
    CHECK(given({shape(RelicOrigin::Water, 4), shape(RelicOrigin::Holy, 6)}) == "water 1");
}

TEST(more_shapes_and_more_corners_make_a_power_stronger) {
    CHECK(given({shape(RelicOrigin::Fire, 3), shape(RelicOrigin::Fire, 3)}) == "triangle 1.5");
    CHECK(given({shape(RelicOrigin::Fire, 3), shape(RelicOrigin::Fire, 3), shape(RelicOrigin::Fire, 3)}) == "triangle 2");
    // a pentagon has the square's, stronger; the triangle's as every shape has it
    CHECK(given({shape(RelicOrigin::Fire, 5)}) == "triangle 1, square 1.5");
    CHECK(given({shape(RelicOrigin::Fire, 7)}) == "triangle 1, square 1, hexagon 1.5");
    CHECK(given({shape(RelicOrigin::Fire, 5), shape(RelicOrigin::Fire, 4)}) == "triangle 1.5, square 2");
}

TEST(the_powers_of_closed_shapes_are_traits_of_the_ship) {
    test::RelicShip bare;
    for (const char* id : {"ember_core", "ash_lung", "furnace_idol"}) bare.take(id);
    run::Reactor reactor;
    reactor.spareLinks = 3;
    (void)reactor.hold(run::originsOf(bare.inventory));
    const run::ReactorSpot near{0, -1}, tip{0, -2}, side{1, -1};
    (void)reactor.place("ember_core", near);
    (void)reactor.place("ash_lung", tip);
    (void)reactor.place("furnace_idol", side);
    const std::vector powers{power("fire_triangle", RelicOrigin::Fire, 3)};
    CHECK(reactor.toggleLink(near, tip) && reactor.toggleLink(tip, side));
    CHECK(run::itemTraits(bare.inventory, reactor, powers).size() == 3);
    CHECK(reactor.toggleLink(near, side));
    const auto traits = run::itemTraits(bare.inventory, reactor, powers);
    CHECK(traits.size() == 4 && traits.back().id == "shape:fire_triangle" && traits.back().strength == 1.f);
    CHECK(traits.front().strength == run::Reactor::LinkedStrength);
}

TEST(every_shipped_power_loads_and_says_what_it_does) {
    const Powers powers;
    int files = 0;
    for (const auto& entry : std::filesystem::directory_iterator(engine::files::dataPath("assets/reactor"))) files += entry.path().extension() == ".json";
    CHECK(files >= 3 && powers.all.size() == static_cast<std::size_t>(files)); // one that is wrong is skipped
    for (std::size_t i = 0; i < powers.all.size(); ++i) {
        const auto& one = powers.all[i];
        CHECK(one.trait && !one.name.empty() && inventory::textAt(one.description, 1.f).value_or("").size() > 20);
        // origin by origin, the smallest first, as the board's screen lists them
        if (i > 0) CHECK(std::pair(powers.all[i - 1].origin, powers.all[i - 1].corners) < std::pair(one.origin, one.corners));
    }
}

TEST(fires_triangle_makes_kills_explode_and_no_more_than_that) {
    Powers powers;
    powers.give({{"fire_triangle", 1.f}});
    const auto first = powers.enemyAt(0.f), weak = powers.enemyAt(80.f, 8.f), beyond = powers.enemyAt(160.f, 8.f), tough = powers.enemyAt(-80.f, 40.f);
    powers.shootDown(first);
    // the blast kills the weak one, which doesn't explode in its turn
    CHECK(powers.bury() == 2 && powers.hullOf(weak) == 0.f && powers.hullOf(beyond) == 8.f && powers.hullOf(tough) == 30.f);
    CHECK(!powers.ecs.hasComponent<combat::Burning>(tough));

    // stronger, it hurts more and reaches further
    powers.give({{"fire_triangle", 1.5f}});
    const auto second = powers.enemyAt(1000.f), near = powers.enemyAt(1080.f, 40.f), further = powers.enemyAt(1130.f, 40.f);
    powers.shootDown(second);
    CHECK(powers.bury() == 1 && powers.hullOf(near) == 25.f && powers.hullOf(further) == 25.f);
}

TEST(fires_square_sets_what_a_blast_hits_on_fire) {
    Powers powers;
    powers.give({{"fire_triangle", 1.f}, {"fire_square", 1.f}});
    const auto first = powers.enemyAt(0.f), tough = powers.enemyAt(80.f, 40.f), beyond = powers.enemyAt(160.f, 40.f);
    powers.shootDown(first);
    CHECK(powers.bury() == 1 && powers.hullOf(tough) == 30.f);
    CHECK(powers.goOn(4.f) == 0 && std::abs(powers.hullOf(tough) - 12.f) < 1e-3f && powers.hullOf(beyond) == 40.f); // 6 a second for 3 s
    // one that burns to death was killed by the ship, and explodes
    const auto third = powers.enemyAt(1000.f), burns = powers.enemyAt(1080.f, 14.f), last = powers.enemyAt(1160.f, 100.f);
    powers.shootDown(third);
    CHECK(powers.bury() == 1 && powers.goOn(1.2f) == 1 && powers.hullOf(burns) == 0.f && powers.hullOf(last) < 100.f);
}

TEST(fires_hexagon_lets_one_blast_set_off_the_next) {
    // a row of weak ones, each in reach of the next only
    const auto left = [](const bool hexagon) {
        Powers powers;
        if (hexagon) powers.give({{"fire_triangle", 1.f}, {"fire_square", 1.f}, {"fire_hexagon", 1.f}});
        else powers.give({{"fire_triangle", 1.f}, {"fire_square", 1.f}});
        const auto first = powers.enemyAt(0.f, 8.f);
        for (int i = 1; i < 10; ++i) (void)powers.enemyAt(static_cast<float>(i) * 80.f, 8.f);
        powers.shootDown(first);
        return 10 - powers.bury();
    };
    CHECK(left(false) == 8 && left(true) == 0);

    // one that isn't burning only makes the triangle's blast
    Powers powers;
    powers.give({{"fire_hexagon", 1.f}});
    const auto cold = powers.enemyAt(0.f), burning = powers.enemyAt(1000.f), near = powers.enemyAt(50.f, 40.f), other = powers.enemyAt(1050.f, 40.f);
    (void)combat::setOnFire(powers.ecs, burning, 1.f, 3.f, powers.ship);
    powers.shootDown(cold);
    powers.shootDown(burning);
    CHECK(powers.bury() == 2 && powers.hullOf(near) == 40.f && powers.hullOf(other) == 28.f);
}

TEST(waters_triangle_slows_those_near_the_ship) {
    Powers powers;
    powers.give({{"water_triangle", 1.f}});
    const auto near = powers.enemyAt(200.f), distant = powers.enemyAt(400.f);
    (void)powers.goOn(0.5f);
    CHECK(std::abs(powers.slowOf(near) - 0.3f) < 1e-5f && powers.slowOf(distant) == 0.f);
    // it goes on for as long as it is near, and no longer
    (void)powers.goOn(3.f);
    CHECK(powers.slowOf(near) > 0.f);
    powers.ecs.getComponent<engine::ecs::Transform>(near).setPosition({500.f, 0.f});
    (void)powers.goOn(1.f);
    CHECK(powers.slowOf(near) == 0.f);
    // however strong, they are never stopped
    powers.give({{"water_triangle", 5.f}});
    powers.ecs.getComponent<engine::ecs::Transform>(near).setPosition({200.f, 0.f});
    (void)powers.goOn(0.5f);
    CHECK(powers.slowOf(near) == 0.75f);
}

TEST(waters_square_throws_those_near_back_when_the_ship_is_hit) {
    Powers powers;
    powers.give({{"water_square", 1.f}});
    const auto right = powers.enemyAt(100.f), left = powers.enemyAt(-200.f), distant = powers.enemyAt(400.f), here = powers.enemyAt(0.f);
    const auto speed = [&](const engine::ecs::Entity enemy) { return powers.ecs.getComponent<engine::physics::Rigidbody>(enemy).velocity.x; };
    powers.tellOfHit(right, powers.ship, true);
    CHECK(speed(right) == 0.f);
    powers.tellOfHit(powers.ship, right, true);
    CHECK(std::abs(speed(right) - 420.f) < 0.01f && std::abs(speed(left) + 420.f) < 0.01f && speed(distant) == 0.f && speed(here) == 0.f);
    CHECK(powers.shown() == 1);
}

TEST(waters_hexagon_freezes_everyone_now_and_then) {
    Powers powers;
    powers.give({{"water_hexagon", 1.f}});
    (void)powers.goOn(20.f); // nobody to freeze: it waits, ready
    CHECK(powers.shown() == 0);
    const auto enemy = powers.enemyAt(600.f), away = powers.enemyAt(2000.f);
    const auto theirs = powers.shotAt(300.f, enemy), ours = powers.shotAt(300.f, powers.ship);
    (void)powers.goOn(0.2f);
    CHECK(powers.slowOf(enemy) == 1.f && powers.slowOf(theirs) == 1.f && powers.slowOf(away) == 0.f && powers.slowOf(ours) == 0.f);
    (void)powers.goOn(1.6f);
    CHECK(powers.slowOf(enemy) == 0.f);
    (void)powers.goOn(8.f);
    CHECK(powers.slowOf(enemy) == 0.f && powers.shown() == 1);
    (void)powers.goOn(2.6f); // 12 s after the first
    CHECK(powers.slowOf(enemy) == 1.f && powers.shown() == 2);
}

TEST(storms_triangle_has_every_eighth_hit_jump_on) {
    Powers powers;
    powers.give({{"storm_triangle", 1.f}});
    const auto hit = powers.enemyAt(0.f, 100.f), second = powers.enemyAt(200.f, 100.f), third = powers.enemyAt(400.f, 100.f),
               fourth = powers.enemyAt(600.f, 100.f), apart = powers.enemyAt(-300.f, 100.f);
    for (int time = 0; time < 7; ++time) powers.tellOfHit(hit, powers.ship, true);
    powers.tellOfHit(hit, powers.ship, false); // a blast, a fire, or lightning
    powers.tellOfHit(powers.ship, hit, true);
    CHECK(powers.hullOf(second) == 100.f);
    powers.tellOfHit(hit, powers.ship, true);
    // to the nearest, and from there to the next; not back, and not to one out of reach
    CHECK(powers.hullOf(second) == 92.f && powers.hullOf(third) == 92.f && powers.hullOf(fourth) == 100.f);
    CHECK(powers.hullOf(hit) == 100.f && powers.hullOf(apart) == 100.f);
}

TEST(storms_square_has_it_jump_further_and_hit_harder) {
    Powers powers;
    powers.give({{"storm_triangle", 1.f}, {"storm_square", 1.5f}});
    std::vector<engine::ecs::Entity> row;
    for (int i = 0; i < 8; ++i) row.push_back(powers.enemyAt(static_cast<float>(i) * 200.f, 100.f));
    for (int time = 0; time < 8; ++time) powers.tellOfHit(row[0], powers.ship, true);
    for (int i = 0; i < 8; ++i) CHECK(powers.hullOf(row[static_cast<std::size_t>(i)]) == (i >= 1 && i <= 5 ? 86.f : 100.f)); // 8, and 4 half as strong again
    // with fewer around, it stops where there is nobody left
    Powers few;
    few.give({{"storm_triangle", 1.f}, {"storm_square", 1.f}});
    const auto one = few.enemyAt(0.f, 100.f), other = few.enemyAt(100.f, 100.f);
    for (int time = 0; time < 8; ++time) few.tellOfHit(one, few.ship, true);
    CHECK(few.hullOf(one) == 100.f && few.hullOf(other) == 88.f);
}

TEST(storms_hexagon_strikes_by_itself) {
    Powers powers;
    powers.give({{"storm_hexagon", 1.f}});
    (void)powers.goOn(5.f); // nobody to strike: it waits, ready
    const auto enemy = powers.enemyAt(500.f, 100.f), away = powers.enemyAt(2000.f, 100.f);
    (void)powers.goOn(0.2f);
    CHECK(powers.hullOf(enemy) == 76.f);
    (void)powers.goOn(1.6f);
    CHECK(powers.hullOf(enemy) == 76.f);
    (void)powers.goOn(0.5f);
    CHECK(powers.hullOf(enemy) == 52.f && powers.hullOf(away) == 100.f);
}

TEST(holys_triangle_blocks_a_hit_and_is_back_after_a_while) {
    Powers powers;
    powers.give({{"holy_triangle", 1.f}});
    const auto enemy = powers.enemyAt(50.f);
    auto hull = [&] { return powers.health(powers.ship).current; };
    const auto hit = [&](const float amount, const combat::DamageType type = combat::DamageType::Projectile) {
        powers.health(powers.ship).invulnerableFor = 0.f;
        return combat::dealDamage(powers.world, powers.ship, {.amount = amount, .source = enemy, .type = type});
    };
    // it has to charge first, or closing the shape again would be a shield each time
    CHECK(!powers.ecs.hasComponent<drawing::Bubble>(powers.ship) && hit(10.f) && hull() == 90.f);
    (void)powers.goOn(20.2f);
    CHECK(powers.ecs.hasComponent<drawing::Bubble>(powers.ship));
    powers.health(powers.ship).invulnerabilityTime = 0.75f;
    CHECK(!hit(50.f) && hull() == 90.f);
    CHECK(powers.health(powers.ship).invulnerableFor == 0.75f && !powers.ecs.hasComponent<drawing::Bubble>(powers.ship)); // safe for a moment
    CHECK(hit(10.f) && hull() == 80.f);
    // opened and closed again it isn't back any sooner; stronger it is
    powers.give({});
    powers.give({{"holy_triangle", 2.f}});
    (void)powers.goOn(9.f);
    CHECK(!powers.ecs.hasComponent<drawing::Bubble>(powers.ship));
    (void)powers.goOn(1.3f);
    CHECK(powers.ecs.hasComponent<drawing::Bubble>(powers.ship));
    // a black hole goes through it
    CHECK(hit(10.f, combat::DamageType::Gravity) && hull() == 70.f && powers.ecs.hasComponent<drawing::Bubble>(powers.ship));
    // open, there is nothing to see of it
    powers.give({});
    (void)powers.goOn(0.3f);
    CHECK(!powers.ecs.hasComponent<drawing::Bubble>(powers.ship));
}

TEST(holys_square_repairs_from_what_the_shield_blocks) {
    Powers powers;
    powers.give({{"holy_triangle", 1.f}, {"holy_square", 1.5f}});
    (void)powers.goOn(20.2f);
    powers.health(powers.ship).current = 50.f;
    CHECK(!combat::dealDamage(powers.world, powers.ship, {.amount = 30.f}) && powers.health(powers.ship).current == 62.f);
}

TEST(holys_hexagon_saves_the_ship_once_a_wave) {
    Powers powers;
    powers.give({{"holy_hexagon", 1.f}});
    const auto wave = [&] { ship::runTraits(powers.world, powers.ship, &ship::Trait::onWaveStarted, engine::ecs::NullEntity, 1); };
    const auto hit = [&](const float amount, const combat::DamageType type = combat::DamageType::Projectile) {
        powers.health(powers.ship).invulnerableFor = 0.f;
        (void)combat::dealDamage(powers.world, powers.ship, {.amount = amount, .type = type});
        return powers.health(powers.ship).current;
    };
    wave();
    CHECK(hit(40.f) == 60.f);  // not a deadly one
    CHECK(hit(500.f) == 1.f);
    (void)powers.goOn(0.1f);
    CHECK(powers.health(powers.ship).invulnerableFor == 2.f);
    // closing the shape again doesn't bring it back; the next wave does
    powers.give({});
    powers.give({{"holy_hexagon", 1.f}});
    powers.health(powers.ship).current = 50.f;
    wave();
    CHECK(hit(50.f) == 1.f); // exactly deadly
    powers.health(powers.ship).current = 50.f;
    CHECK(hit(49.f) == 1.f && hit(1.f) == 0.f);

    Powers other;
    other.give({{"holy_hexagon", 1.f}});
    CHECK(combat::dealDamage(other.world, other.ship, {.amount = 500.f, .type = combat::DamageType::Gravity}));
    CHECK(other.health(other.ship).current == 0.f);
}

TEST(cosmics_triangle_pulls_scrap_from_far_away) {
    Powers powers;
    const auto& reach = powers.ecs.getComponent<inventory::PickupReach>(powers.ship).tuning;
    const float before = reach.magnetRadius, touch = reach.pickupRadius;
    powers.give({{"cosmic_triangle", 1.f}});
    // only that: what it touches, and what E reaches, stay as they were
    CHECK(powers.ecs.getComponent<inventory::PickupReach>(powers.ship).tuning.magnetRadius == before * 4.5f);
    CHECK(powers.ecs.getComponent<inventory::PickupReach>(powers.ship).tuning.pickupRadius == touch);
    powers.give({});
    CHECK(powers.ecs.getComponent<inventory::PickupReach>(powers.ship).tuning.magnetRadius == before);
}

TEST(cosmics_square_bends_enemy_shots_around_the_ship) {
    // how close a shot comes that would pass `off` px from the ship's middle, and how fast it is then
    const auto closest = [](const bool bends, const float off, const bool ours) {
        Powers powers;
        if (bends) powers.give({{"cosmic_square", 1.f}});
        const auto shot = powers.shotAt(-400.f, ours ? powers.ship : powers.enemyAt(-400.f));
        powers.ecs.getComponent<engine::ecs::Transform>(shot).setPosition({-400.f, off});
        powers.ecs.getComponent<engine::physics::Rigidbody>(shot).velocity = {300.f, 0.f};
        float least = 1000.f;
        for (int step = 0; step < 180; ++step) {
            powers.ecs.update(1.f / 60.f);
            least = std::min(least, powers.ecs.getComponent<engine::ecs::Transform>(shot).getPosition().length());
        }
        CHECK(std::abs(powers.ecs.getComponent<engine::physics::Rigidbody>(shot).velocity.length() - 300.f) < 0.5f);
        return least;
    };
    CHECK(closest(false, 5.f, false) < 6.f);
    for (const float off : {-20.f, -5.f, 0.f, 5.f, 20.f}) CHECK(closest(true, off, false) > 60.f);
    CHECK(closest(true, 5.f, true) < 6.f); // not its own
}

TEST(cosmics_hexagon_opens_a_rift_where_the_most_enemies_are) {
    Powers powers;
    powers.give({{"cosmic_hexagon", 1.f}});
    const auto opened = [&] { return powers.scripts.state()["opened"].get<std::string>(); };
    (void)powers.goOn(20.f); // nobody there: it waits, ready
    CHECK(opened().empty());
    const auto alone = powers.enemyAt(-700.f, 100.f), one = powers.enemyAt(400.f, 100.f), two = powers.enemyAt(480.f, 100.f), three = powers.enemyAt(530.f, 100.f),
               away = powers.enemyAt(1500.f, 100.f);
    (void)powers.goOn(0.2f);
    CHECK(opened() == "rift 470");
    (void)powers.goOn(4.5f);
    // 16 a second for 4 s
    for (const auto enemy : {one, two, three}) CHECK(std::abs(powers.hullOf(enemy) - 36.f) < 1e-3f);
    CHECK(powers.hullOf(alone) == 100.f && powers.hullOf(away) == 100.f && powers.health(powers.ship).current == 100.f);
    (void)powers.goOn(8.f);
    CHECK(std::abs(powers.hullOf(one) - 36.f) < 1e-3f);
}

TEST(machines_triangle_gets_more_scrap) {
    Powers powers;
    powers.give({{"machine_triangle", 1.f}});
    CHECK(ship::statsOf(powers.ecs, powers.ship).scrapGain == 1.25f);
    powers.give({{"machine_triangle", 2.f}});
    CHECK(ship::statsOf(powers.ecs, powers.ship).scrapGain == 1.5f);
}

TEST(machines_square_and_hexagon_have_drones_that_shoot) {
    Powers powers;
    const auto drones = [&] {
        int count = 0;
        powers.ecs.view<ship::Drone>().each([&](const engine::ecs::Entity, const ship::Drone&) { ++count; });
        return count;
    };
    powers.give({{"machine_square", 1.f}});
    (void)powers.goOn(2.f);
    CHECK(drones() == 1 && powers.casts().empty()); // nobody to shoot at
    const auto enemy = powers.enemyAt(700.f, 100.f);
    (void)powers.goOn(1.f);
    CHECK(powers.casts().empty()); // too far
    powers.ecs.getComponent<engine::ecs::Transform>(enemy).setPosition({300.f, 0.f});
    (void)powers.goOn(1.f);
    CHECK(powers.casts() == "drone_bolt 4 drone_bolt 4 "); // at once, and 0.6 s later

    powers.give({{"machine_square", 1.5f}, {"machine_hexagon", 1.f}});
    (void)powers.goOn(0.2f);
    CHECK(drones() == 3);
    // opened again, they leave
    powers.give({});
    (void)powers.goOn(1.f);
    CHECK(drones() == 0);
}
