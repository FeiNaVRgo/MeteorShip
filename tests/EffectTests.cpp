// Reading action effects (assets/effects/actions.json and entities' "effects"): the
// kinds that change how an entity is drawn, and that the shipped file still loads.

#include <string>

#include <boost/json.hpp>

#include "TestFramework.h"
#include "game/Content/ActionTable.h"
#include "game/Content/Look.h"
#include "engine/Graphics/ShaderEffect.h"
#include "engine/Scripting/ScriptManager.h"
#include "engine/Utility/DataPath.h"
#include "engine/Utility/Json.h"

using namespace ms;

namespace {
    // the one effect in {"test": [<effect>]}
    content::EffectSpec parseOne(const std::string& effect) {
        const auto value = boost::json::parse(R"({"test": [)" + effect + "]}");
        const auto table = content::parseActionTable(engine::utility::json::Reader(value.as_object(), "test"), {});
        return table->find("test")->second.front();
    }
}

TEST(tint_effect_reads_colour_duration_and_glow) {
    const auto tint = parseOne(R"({"tint": [255, 90, 90], "duration": 0.12, "glow": 2})");
    CHECK(tint.kind == content::EffectSpec::Kind::Tint);
    CHECK(tint.color == sf::Color(255, 90, 90));
    CHECK(tint.duration == 0.12f);
    CHECK(tint.glow == 2.f);
    CHECK(parseOne(R"({"tint": "#00ff00"})").color == sf::Color(0, 255, 0));
    CHECK_THROWS(parseOne(R"({"tint": "red"})"));
}

TEST(blink_without_duration_lasts_while_invulnerable) {
    const auto blink = parseOne(R"({"blink": 0.35, "rate": 8})");
    CHECK(blink.kind == content::EffectSpec::Kind::Blink);
    CHECK(blink.alpha == 0.35f);
    CHECK(blink.rate == 8.f);
    CHECK(!blink.durationSet); // Actions.cpp then uses the subject's invulnerable time
    CHECK(parseOne(R"({"blink": 0.5, "duration": 1})").durationSet);
    // opacity is kept to 0-1, and a blink needs a rate above 0
    CHECK(parseOne(R"({"blink": 3})").alpha == 1.f);
    CHECK_THROWS(parseOne(R"({"blink": 0.5, "rate": 0})"));
}

TEST(sprite_effect_glow_defaults_to_one_and_is_capped) {
    CHECK(parseOne(R"({"sprite": "Impact"})").glow == 1.f);
    CHECK(parseOne(R"({"sprite": "Impact", "glow": 0})").glow == 0.f);
    CHECK(parseOne(R"({"sprite": "Impact", "glow": 9})").glow == 4.f);
}

TEST(shipped_actions_file_loads_with_the_moved_effects) {
    engine::utility::initDataRoot();
    engine::scripting::ScriptManager scripts;
    const auto value = boost::json::parse(engine::utility::readTextFile(engine::utility::dataPath("assets/effects/actions.json"),
                                                                "actions"));
    const auto table = content::parseActionTable(engine::utility::json::Reader(value.as_object(), "actions.json"),
                                                 {.manager = &scripts});
    const auto has = [&table](const std::string& action, const content::EffectSpec::Kind kind) {
        const auto found = table->find(action);
        if (found == table->end()) return false;
        for (const auto& effect : found->second) {
            if (effect.kind == kind) return true;
        }
        return false;
    };
    using Kind = content::EffectSpec::Kind;
    // what the C++ used to do by itself
    CHECK(has("hit", Kind::Tint));
    CHECK(has("player_hit", Kind::Tint));
    CHECK(has("player_hit", Kind::Blink));
    CHECK(has("impact", Kind::Sprite));
    CHECK(has("crit", Kind::Sprite));
    CHECK(has("explode", Kind::Sprite));
    CHECK(has("death", Kind::Sprite));
    CHECK(has("player_death", Kind::Sprite));
    // every sound the C++ used to play itself (only a turret's fire_sound stays a JSON field)
    for (const auto* action : {"hit", "player_hit", "explode", "death", "player_death", "pickup", "pickup_scrap",
                               "wave_start", "shop_open", "shop_buy", "shop_repair"}) {
        CHECK(has(action, Kind::Sound));
    }
}

TEST(shader_effect_keeps_only_uniforms_the_shader_uses) {
    auto used = engine::graphics::UniformTable::ofNames({"color", "time"});
    engine::graphics::ShaderEffect effect;
    effect.name = "test";
    effect.uses = &used;
    effect.setUniform("color", 1.f);
    effect.setUniform("colour", 1.f); // a typo: warned about once and dropped
    CHECK(effect.uniforms.size() == 1);
    CHECK(effect.uniforms.front().name == "color");
    // entity state is set only for what the shader declares
    CHECK(effect.usesUniform("time"));
    CHECK(!effect.usesUniform("health"));

    // when the driver couldn't say, every value is kept (the old behaviour), but no
    // optional entity value is sent
    engine::graphics::ShaderEffect unknown;
    unknown.setUniform("anything", 1.f);
    CHECK(unknown.uniforms.size() == 1);
    CHECK(!unknown.usesUniform("anything"));
}

TEST(shader_effects_get_the_shader_defaults_back) {
    // one program for every effect using the shader: what one effect set must not stay
    // for the next (an enemy's hit flash at 0.6, then the player's at the default 0.85)
    auto table = engine::graphics::UniformTable::ofFloats({{"amount", 0.85f}, {"time", 0.f}});
    sf::Shader shader; // never compiled: nothing reaches OpenGL
    engine::graphics::ShaderEffect enemy;
    enemy.shader = &shader;
    enemy.uses = &table;
    enemy.setUniform("amount", 0.6f);
    engine::graphics::ShaderEffect player = enemy;
    player.uniforms.clear();

    enemy.apply(0.f);
    CHECK(table.held("amount") == 0.6f);
    player.apply(0.f);
    CHECK(table.held("amount") == 0.85f);
    enemy.apply(2.f);
    CHECK(table.held("amount") == 0.6f);
    CHECK(table.held("time") == 2.f);

    // a value the program holds already isn't sent again
    const auto sent = table.calls();
    enemy.apply(2.f);
    CHECK(table.calls() == sent);
    // nor one the shader doesn't use, and an engine value never overrides the effect's own
    enemy.setIfUsed("health", 0.5f);
    enemy.setIfUsed("amount", 0.1f);
    CHECK(table.calls() == sent);
    CHECK(table.held("amount") == 0.6f);
}

TEST(light_fade_and_screen_follow_are_read) {
    CHECK(parseOne(R"({"light": {"radius": 100}})").light.fade == engine::components::LightFade::Quadratic);
    CHECK(parseOne(R"({"light": {"radius": 100, "fade": "linear"}})").light.fade == engine::components::LightFade::Linear);
    CHECK(parseOne(R"({"light": {"radius": 100, "fade": "none"}})").light.fade == engine::components::LightFade::None);
    CHECK_THROWS(parseOne(R"({"light": {"fade": "slowly"}})"));
    CHECK(parseOne(R"({"screen": "shockwave", "follow": true})").follow);
    CHECK(!parseOne(R"({"screen": "shockwave"})").follow);
}

TEST(shipped_files_have_the_pickup_looks) {
    engine::utility::initDataRoot();
    engine::scripting::ScriptManager scripts;
    const auto value = boost::json::parse(engine::utility::readTextFile(engine::utility::dataPath("assets/effects/actions.json"),
                                                                "actions"));
    const auto table = content::parseActionTable(engine::utility::json::Reader(value.as_object(), "actions.json"),
                                                 {.manager = &scripts});
    // the blink before a pickup vanishes, which PickupSystem used to draw itself
    const auto expiring = table->find("pickup_expiring");
    CHECK(expiring != table->end());
    CHECK(expiring->second.front().kind == content::EffectSpec::Kind::Blink);
    CHECK(!expiring->second.front().durationSet); // lasts as long as the pickup has left

    const auto look = content::loadLook(engine::utility::dataPath("assets/effects/look.json"));
    CHECK(look.pickups.scrapColor == sf::Color(255, 205, 70));
    CHECK(look.pickups.scrapGlow == 1.5f);
    CHECK(look.pickups.lootGlow == 1.5f);
}
