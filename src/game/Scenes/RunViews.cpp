#include "game/Scenes/RunViews.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <optional>
#include <utility>

#include <lua.hpp>
#include <sol/sol.hpp>

#include "engine/ECS/Transform.h"
#include "engine/ECS/World.h"
#include "engine/Spatial/ChunkMember.h"
#include "game/Combat/Health.h"
#include "game/Content/Catalog.h"
#include "game/Enemies/Enemy.h"
#include "game/Game.h"
#include "game/Inventory/Inventory.h"
#include "game/Inventory/ItemInfo.h"
#include "game/Inventory/Pickup.h"
#include "game/Items/ItemTypes.h"
#include "game/Run/Shop.h"
#include "game/Run/Waves.h"
#include "game/Scenes/StatIcons.h"
#include "game/Screens/DebugOverlay.h"
#include "game/Screens/ItemLook.h"
#include "game/Screens/Ui.h"
#include "game/Ship/Abilities.h"
#include "game/Ship/Controls.h"
#include "ui/Console.h"
#include "ui/Draw.h"
#include "ui/Graph/Model.h"
#include "ui/Graph/Node.h"
#include "ui/Nuklear/nuklear_config.h"

namespace ms::scenes {
    namespace {
        using screens::capitalized;
        using screens::upper;
        using ui::graph::colorText;

        // fills the view's model through a writer of raw sets (ui/Graph/Model.h)
        template<typename Fill>
        void writeModel(const sol::table& model, Fill&& fill) {
            if (!model.valid()) return;
            lua_State* lua = model.lua_state();
            const int top = lua_gettop(lua);
            model.push();
            {
                const ui::graph::TableWriter out(lua, lua_gettop(lua));
                fill(out);
            }
            lua_settop(lua, top);
        }
    }

    void RunViews::open() {
        hud = game.getUi().show("hud");
        minimapView = game.getUi().show("minimap");
    }

    void RunViews::close() {
        for (auto* view : {&hud, &minimapView, &mapView, &shopView, &pauseView, &reportView, &promptView, &loadoutView, &reactorView, &debugView}) {
            game.getUi().hide(*view);
            *view = 0;
        }
        promptItem = nullptr;
    }

    screens::HullReading RunViews::hull() const {
        const auto* health = world.getECS().tryGetComponent<combat::Health>(run.player);
        if (!health) return {};
        return {.current = health->current, .max = health->max, .dead = health->dead, .present = true};
    }

    bool RunViews::keepShown(screens::Ui& ui, ViewId& view, const std::string_view name, const bool wanted) {
        if (wanted && view == 0) {
            view = ui.show(name);
        } else if (!wanted && view != 0) {
            ui.hide(view);
            view = 0;
        }
        return view != 0;
    }

    void RunViews::writeHud(screens::Ui& ui, const screens::HullReading& hull, const int bestScore) {
        abilityReadings.clear();
        if (const auto* abilities = world.getECS().tryGetComponent<ship::Abilities>(run.player); abilities && hull.present && !hull.dead) {
            for (const auto& ability : abilities->list) {
                const auto input = ship::abilityInput(game.getControls(), ability.key, ability.action);
                abilityReadings.push_back({.name = ability.name,
                                           .key = input ? engine::input::inputName(*input) : std::string{},
                                           .readiness = ability.readiness(),
                                           .remaining = ability.remaining,
                                           .active = ability.active});
            }
        }
        std::vector<std::string> news;
        for (const auto& toast : run.toasts) news.push_back(toast.text);
        int wave = waves.waveNumber();
        std::string waveNote;
        if (waves.empty()) {
            waveNote = "no waves";
        } else if (run.shopOpen) {
            waveNote = "shop open";
        } else if (waves.betweenWaves()) {
            wave += 1;
            waveNote = std::format("in {:.0f}s", std::ceil(waves.pauseRemaining()));
        }
        // the HUD: the run's readings into its view's model (its controller and layout run
        // in the stage's pulse, at the end of the frame)
        ui.hudData({.hull = hull,
                    .stats = run.stats,
                    .inventory = inventory,
                    .abilities = abilityReadings,
                    .news = news,
                    .wave = wave,
                    .waveNote = waveNote,
                    .bestScore = bestScore,
                    .scrap = run.scrap,
                    .loadoutOpen = run.loadoutOpen && run.playing(),
                    .loadoutRight = [&] {
                        const auto panel = loadoutView != 0 ? ui.nodeBounds(loadoutView, "panel") : std::nullopt;
                        return panel ? panel->position.x + panel->size.x : 0.f;
                    }()},
                   ui.model(hud));
    }

    void RunViews::writeShop(screens::Ui& ui, const screens::HullReading& hull) {
        const auto& catalog = game.getCatalog();
        const int scrap = run.scrap;
        writeModel(ui.model(shopView), [&](const ui::graph::TableWriter& out) {
            out.integer("wave", run.shopWave);
            out.integer("scrap", scrap);
            const auto& offers = shop.getOffers();
            // as tall as its rows
            out.number("height", 220.0 + 48.0 * static_cast<double>(offers.size()));
            // the HUD's status column over it has a row for each
            out.integer("abilities", static_cast<long long>(abilityReadings.size()));
            const auto list = out.table("offers");
            for (std::size_t i = 0; i < offers.size(); ++i) {
                const auto& [item, sold] = offers[i];
                const int price = shop.asking(item.price);
                const auto* stocked = catalog.find(item.kind, item.id);
                const auto info = stocked ? items::describe(*stocked) : inventory::ItemInfo{.kind = std::string(inventory::nameOf(item.kind))};
                std::string blocked;
                if (sold) blocked = "SOLD";
                else if (const auto refusal = stocked ? inventory.whyNot(*stocked) : std::nullopt) blocked = refusal->button;
                else if (scrap < price) blocked = std::format("NEED {}", price);
                const auto colors = screens::colorsOf(info.look);
                const auto row = list.item(static_cast<int>(i) + 1);
                row.integer("index", static_cast<long long>(i) + 1);
                row.text("name", item.name);
                // a relic's quality in place of its kind, which its colour and picture show
                row.text("kind", upper(info.quality ? info.quality->name : info.kind));
                const auto pips = row.table("pips");
                const int rank = info.quality ? info.quality->rank : 0;
                for (int pip = 1; pip <= rank; ++pip) (void)pips.item(pip);
                pips.resize(rank);
                row.text("line", colorText(colors.line));
                row.text("fill", colorText(colors.fill));
                row.handle("picture", ui.pictureNumber(info.icon));
                row.text("button", blocked.empty() ? std::format("BUY {}", price) : blocked);
                row.boolean("blocked", !blocked.empty());
            }
            list.resize(static_cast<int>(offers.size()));
            out.text("repair", std::format("Hull repair +{}%", std::lround(run::Shop::RepairFraction * 100.f)));
            const int repairPrice = shop.asking(run::Shop::RepairPrice);
            const std::string repairBlocked = hull.full() ? "FULL" : scrap < repairPrice ? std::format("NEED {}", repairPrice) : "";
            out.text("repair_button", repairBlocked.empty() ? std::format("FIX {}", repairPrice) : repairBlocked);
            out.boolean("repair_blocked", !repairBlocked.empty());
            out.text("reroll_button", std::format("REROLL {}", shop.rerollPrice()));
            out.boolean("reroll_blocked", scrap < shop.rerollPrice());
            out.text("message", run.shopMessage);
        });
    }

    void RunViews::writeLoadout(screens::Ui& ui) {
        using inventory::ItemKind;
        using inventory::SlotAddress;
        const auto writeSlot = [&](const ui::graph::TableWriter& slot, const SlotAddress& address) {
            const auto* spell = inventory.spellAt(address);
            slot.boolean("full", spell != nullptr);
            // false, not nil: a nil would be looked up in the mount around the slot (its picture)
            if (const int picture = spell ? ui.pictureNumber(spell->getIcon()) : 0; picture > 0) slot.integer("picture", picture);
            else slot.boolean("picture", false);
            slot.text("kind", spell ? items::lookOf(*spell) : "empty");
            // uses left, in the corner; red once used up
            if (const auto uses = inventory.usesLeft(address)) {
                slot.text("uses", std::to_string(std::max(0, *uses)));
                slot.boolean("used_up", *uses <= 0);
            } else {
                slot.boolean("uses", false);
                slot.boolean("used_up", false);
            }
        };
        const auto shop = shopView != 0 ? ui.nodeBounds(shopView, "panel") : std::nullopt;
        writeModel(ui.model(loadoutView), [&](const ui::graph::TableWriter& out) {
            const auto mountCount = inventory.slotCount(inventory::ItemKind::Turret);
            const auto mounts = out.table("mounts");
            for (std::size_t i = 0; i < mountCount; ++i) {
                const auto mount = mounts.item(static_cast<int>(i) + 1);
                mount.text("collection", "mount");
                mount.integer("index", static_cast<long long>(i) + 1);
                const auto* turret = inventory.turretAt(i);
                mount.boolean("full", turret != nullptr);
                mount.boolean("empty", turret == nullptr);
                const auto slots = mount.table("slots");
                if (!turret) {
                    mount.text("kind", "empty");
                    mount.clear("picture");
                    slots.resize(0);
                    continue;
                }
                mount.text("kind", "turret");
                mount.handle("picture", ui.pictureNumber(turret->getIcon()));
                mount.text("name", turret->getName());
                const bool manual = turret->getTargetMode() == inventory::TurretTargetMode::Manual;
                mount.boolean("manual", manual);
                mount.text("aim", manual ? "M" : "A");
                const auto capacity = inventory.turretCapacity(i);
                std::size_t filled = 0;
                for (std::size_t s = 0; s < capacity; ++s) {
                    const SlotAddress address{ItemKind::Spell, s, i};
                    const auto slot = slots.item(static_cast<int>(s) + 1);
                    slot.text("collection", "turret");
                    slot.integer("index", static_cast<long long>(s) + 1);
                    slot.integer("turret", static_cast<long long>(i) + 1);
                    writeSlot(slot, address);
                    if (inventory.hasItem(address)) ++filled;
                }
                slots.resize(static_cast<int>(capacity));
                mount.text("count", std::format("{}/{}", filled, capacity));
                const auto& stats = turret->getStats();
                mount.text("mana_text", std::format("{:.0f}/{:.0f}", std::floor(turret->getMana()), stats.manaMax));
                mount.number("mana", stats.manaMax > 0.f ? turret->getMana() / stats.manaMax : 0.f);
                const bool recharging = turret->getRechargeRemaining() > 0.f && stats.rechargeTime > 0.f;
                mount.boolean("recharging", recharging);
                mount.number("recharge", recharging ? std::clamp(turret->getRechargeRemaining() / stats.rechargeTime, 0.f, 1.f) : 0.f);
            }
            mounts.resize(static_cast<int>(mountCount));

            const auto backpack = out.table("backpack");
            const auto count = inventory.slotCount(inventory::ItemKind::Spell);
            std::size_t carried = 0;
            for (std::size_t s = 0; s < count; ++s) {
                const SlotAddress address{ItemKind::Spell, s};
                const auto slot = backpack.item(static_cast<int>(s) + 1);
                slot.text("collection", "backpack");
                slot.integer("index", static_cast<long long>(s) + 1);
                writeSlot(slot, address);
                if (inventory.hasItem(address)) ++carried;
            }
            backpack.resize(static_cast<int>(count));
            out.text("carried", std::format("{}/{}", carried, count));
            // the kinds it has no slots for: a row for each it holds any of, only to look at
            const auto lists = out.table("lists");
            int rows = 0;
            inventory::ItemTypes::forEach([&]<typename T>() {
                constexpr auto kind = inventory::kindOf<T>;
                const auto& held = inventory.slots<T>();
                if (items::infoOf(kind).slots > 0 || held.empty()) return;
                const auto name = inventory::pluralOf(kind);
                const auto list = lists.item(++rows);
                list.text("title", upper(name));
                const auto slots = list.table("slots");
                int place = 0;
                for (const auto& item : held) {
                    const auto slot = slots.item(++place);
                    slot.text("collection", name);
                    slot.integer("index", place);
                    slot.boolean("full", true);
                    slot.text("kind", items::lookOf(*item));
                    slot.handle("picture", ui.pictureNumber(item->getIcon()));
                }
                slots.resize(place);
            });
            lists.resize(rows);
            // what the colours mean, for the kinds with slots whose items don't all look alike
            // (a list's cards say it)
            const auto legend = out.table("legend");
            int looks = 0;
            for (const auto kind : inventory::AllItemKinds) {
                if (items::infoOf(kind).slots == 0) continue;
                for (const auto look : items::infoOf(kind).looks) {
                    const auto entry = legend.item(++looks);
                    entry.text("look", look);
                    entry.text("name", capitalized(look));
                }
            }
            legend.resize(looks);
            // the shop's panel, for a drop over it to count as missed
            if (shop) out.number("shop_left", shop->position.x);
            else out.clear("shop_left");
        });
    }

    void RunViews::writeReactor(screens::Ui& ui) {
        const auto& reactor = run.reactor;
        const auto origins = run::originsOf(inventory);
        const auto relicOf = [&](const std::string_view id) -> const inventory::Relic* {
            for (const auto& relic : inventory.slots<inventory::Relic>()) {
                if (relic && relic->getId() == id) return &*relic;
            }
            return nullptr;
        };
        const auto writeSpot = [](const ui::graph::TableWriter& out, const run::ReactorSpot spot) {
            out.integer("q", spot.q);
            out.integer("r", spot.r);
        };
        const auto writeRelic = [&](const ui::graph::TableWriter& out, const std::string& id) {
            const auto* relic = relicOf(id);
            out.boolean("full", relic != nullptr);
            out.text("relic", id);
            out.text("kind", relic ? items::lookOf(*relic) : "empty");
            if (relic) out.handle("picture", ui.pictureNumber(relic->getIcon()));
            else out.clear("picture");
        };
        writeModel(ui.model(reactorView), [&](const ui::graph::TableWriter& out) {
            out.integer("scrap", run.scrap);
            out.boolean("shop_open", run.shopOpen);
            out.integer("spare_links", reactor.spareLinks);
            out.integer("spare_sockets", reactor.spareSockets);
            out.integer("link_price", shop.asking(reactor.linkPrice()));
            out.integer("socket_price", shop.asking(reactor.socketPrice()));
            int count = 0;
            const auto sockets = out.table("sockets");
            for (const auto& [at, relic] : reactor.sockets) {
                const auto socket = sockets.item(++count);
                writeSpot(socket, at);
                writeRelic(socket, relic);
                socket.boolean("strong", reactor.isStrengthened(relic, origins));
                socket.boolean("added", reactor.isAdded(at));
            }
            sockets.resize(count);
            count = 0;
            const auto links = out.table("links");
            for (const auto& place : reactor.linkPlaces()) {
                const auto link = links.item(++count);
                writeSpot(link, place.a);
                link.integer("q2", place.b.q);
                link.integer("r2", place.b.r);
                const bool placed = reactor.linked(place.a, place.b);
                link.boolean("placed", placed);
                // the origin it joins, whose colour it has
                const auto origin = placed ? reactor.joins(place, origins) : std::nullopt;
                if (origin) link.text("look", engine::core::enumNameView(*origin));
                else link.clear("look");
            }
            links.resize(count);
            count = 0;
            const auto spots = out.table("spots");
            for (const auto spot : reactor.freeSpots()) writeSpot(spots.item(++count), spot);
            spots.resize(count);
            count = 0;
            const auto held = out.table("hold");
            for (const auto& relic : reactor.inHold) writeRelic(held.item(++count), relic);
            held.resize(count);
            count = 0;
            const auto shapes = out.table("shapes");
            const auto closed = reactor.shapes(origins);
            for (const auto& [origin, corners] : closed) {
                const auto shape = shapes.item(++count);
                shape.text("look", engine::core::enumNameView(origin));
                int corner = 0;
                const auto list = shape.table("corners");
                for (const auto spot : corners) writeSpot(list.item(++corner), spot);
                list.resize(corner);
            }
            shapes.resize(count);
            // what every origin's shapes do, and which of it the ship has now
            count = 0;
            const auto powers = out.table("powers");
            const auto given = run::powersOf(closed, catalog.getShapePowers());
            for (const auto& power : catalog.getShapePowers()) {
                const auto now = std::ranges::find(given, &power, &run::GivenPower::power);
                const float strength = now == given.end() ? 1.f : now->strength;
                const auto line = powers.item(++count);
                line.text("look", engine::core::enumNameView(power.origin));
                line.text("shape", upper(run::shapeName(static_cast<std::size_t>(power.corners))));
                line.text("name", power.name);
                line.text("text", inventory::textAt(power.description, strength).value_or(""));
                line.boolean("active", now != given.end());
                line.boolean("stronger", strength > 1.f);
                line.text("strength", strength > 1.f ? inventory::formatSigned((strength - 1.f) * 100.f) + "%" : "");
            }
            powers.resize(count);
            count = 0;
            const auto all = out.table("origins");
            for (const auto origin : engine::core::enumValues<inventory::RelicOrigin>) {
                const auto one = all.item(++count);
                one.text("look", engine::core::enumNameView(origin));
                one.integer("shapes", static_cast<int>(std::ranges::count(closed, origin, &run::ReactorShape::origin)));
                one.integer("relics", static_cast<int>(std::ranges::count(origins, origin, &run::RelicOrigins::value_type::second)));
            }
            all.resize(count);
        });
    }

    void RunViews::writeMap(screens::Ui& ui, const ViewId view) {
        const auto shop = shopView != 0 ? ui.nodeBounds(shopView, "panel") : std::nullopt;
        const auto loadout = loadoutView != 0 ? ui.nodeBounds(loadoutView, "panel") : std::nullopt;
        writeModel(ui.model(view), [&](const ui::graph::TableWriter& out) {
            const auto writePlace = [](const ui::graph::TableWriter& place, const sf::Vector2f at) {
                place.number("x", at.x);
                place.number("y", at.y);
            };
            auto& ecs = world.getECS();
            const auto* ship = ecs.tryGetComponent<engine::ecs::Transform>(run.player);
            {
                const auto place = out.table("ship");
                place.boolean("present", ship != nullptr);
                if (ship) {
                    writePlace(place, ship->getPosition());
                    // 0 is nose up, turning clockwise
                    place.number("turn", ship->getRotation().asDegrees());
                }
            }
            writePlace(out.table("camera"), world.getCamera().getCenter());
            writePlace(out.table("start"), run.map.start);
            out.number("chunk_size", world.getChunks().getGrid().size());
            out.integer("explored", std::ranges::count_if(run.map.getChunks(), [](const auto& chunk) { return chunk.second.seen != 0; }));
            // the minimap makes way for what is open
            out.boolean("covered", run.mapOpen || run.over());
            if (shop) out.number("shop_left", shop->position.x);
            else out.clear("shop_left");
            if (loadout) out.number("loadout_right", loadout->position.x + loadout->size.x);
            else out.clear("loadout_right");

            int count = 0;
            const auto enemies = out.table("enemies");
            // not the frozen ones out in loaded chunks
            ecs.view<enemies::Enemy, engine::ecs::Transform>(engine::ecs::exclude<engine::spatial::Dormant>).each(
                [&](const engine::ecs::Entity entity, const enemies::Enemy&, const engine::ecs::Transform& transform) {
                    const auto* health = ecs.tryGetComponent<combat::Health>(entity);
                    if (health && health->dead) return;
                    const auto enemy = enemies.item(++count);
                    writePlace(enemy, transform.getPosition());
                    enemy.number("hull", health ? health->max : 0.f);
                });
            enemies.resize(count);

            count = 0;
            const auto landmarks = out.table("landmarks");
            for (const auto& [id, at, min, max] : run.map.getLandmarks()) {
                const auto landmark = landmarks.item(++count);
                writePlace(landmark, at);
                const auto* structure = catalog.findStructure(id);
                landmark.text("name", structureName(catalog, id));
                landmark.text("icon", structure ? structure->mapIcon : std::string());
                if (structure && structure->mapColor) landmark.text("color", colorText(ui::draw::rgba(*structure->mapColor)));
                else landmark.clear("color");
                landmark.text("id", id);
            }
            landmarks.resize(count);

            count = 0;
            const auto waypoints = out.table("waypoints");
            for (const auto& waypoint : run.map.getWaypoints()) {
                const auto place = waypoints.item(++count);
                place.integer("index", count);
                writePlace(place, waypoint.at);
                place.text("name", waypoint.name);
                place.text("color", waypoint.color);
                place.boolean("shown", waypoint.shown);
            }
            waypoints.resize(count);
        });
    }

    void RunViews::drawPickupPrompt(screens::Ui& ui) {
        const inventory::Pickup* pickup = nullptr;
        const engine::ecs::Transform* transform = nullptr;
        if (run.playing() && !run.mapOpen && !ui::Console::isOpen()) {
            auto& ecs = world.getECS();
            if (const auto* reach = ecs.tryGetComponent<inventory::PickupReach>(run.player); reach && reach->inReach) {
                pickup = ecs.tryGetComponent<inventory::Pickup>(*reach->inReach);
                transform = ecs.tryGetComponent<engine::ecs::Transform>(*reach->inReach);
                if (pickup && (pickup->taken || !transform)) pickup = nullptr;
            }
        }
        if (!keepShown(ui, promptView, "pickup_prompt", pickup != nullptr)) {
            promptItem = nullptr;
            return;
        }
        auto model = ui.model(promptView);
        // its card, made again only when it is another item
        const auto* item = pickup->item.get();
        if (item != promptItem) {
            promptItem = item;
            if (item) model["card"] = ui.itemCardModel(sol::state_view(model.lua_state()), items::describe(*item));
            else model["card"] = sol::lua_nil;
        }
        const auto center = sf::Vector2f(game.getMainWindow().mapCoordsToPixel(transform->getPosition(), world.getCamera()));
        const auto refusal = item ? inventory.whyNot(*item) : std::nullopt;
        const auto shop = shopView != 0 ? ui.nodeBounds(shopView, "panel") : std::nullopt;
        writeModel(model, [&](const ui::graph::TableWriter& out) {
            out.number("x", center.x);
            out.number("y", center.y);
            out.text("label", pickup->label.empty() ? std::string_view("it") : std::string_view(pickup->label));
            // whether E picks it up, and why not
            out.boolean("room", !refusal);
            if (refusal) out.text("refusal", refusal->prompt);
            else out.clear("refusal");
            // the shop's left edge, for the card to keep clear of
            if (shop) out.number("shop_left", shop->position.x);
            else out.clear("shop_left");
        });
    }

    void RunViews::draw(const int bestScore) {
        auto& ui = game.getUi();
        const auto reading = hull();
        writeHud(ui, reading, bestScore);
        writeMap(ui, minimapView);

        // the shop between waves (its controller asks for what is bought through `run`); it
        // waits for the map to close
        if (keepShown(ui, shopView, "shop", run.shopOpen && run.playing() && !run.mapOpen)) writeShop(ui, reading);

        // TAB: every slot, drag and drop (its controller moves and throws through `run`)
        if (keepShown(ui, loadoutView, "loadout", run.loadoutOpen && run.playing())) writeLoadout(ui);
        // its REACTOR button: the relics' board, over it
        if (keepShown(ui, reactorView, "reactor", run.reactorOpen && run.loadoutOpen && run.playing())) writeReactor(ui);

        // F1: the numbers, the chunk tags and the chunk map
        if (keepShown(ui, debugView, "debug", world.debugDraw)) debugOverlay.write(ui.model(debugView), world, game.getMainWindow());
        // "Press E to pick up ..." over the item the ship is next to
        drawPickupPrompt(ui);

        // M: the map screen
        if (keepShown(ui, mapView, "map", run.mapOpen && run.playing())) writeMap(ui, mapView);

        (void)keepShown(ui, pauseView, "pause", run.state == run::CurrentRun::State::Paused);
        // the ship was lost: the report, played out by its controller (it sounds its own
        // ticks and the stamp, and RESTART / MAIN MENU go through `run`)
        const bool reportWasShown = reportView != 0;
        if (keepShown(ui, reportView, "run_report", run.over()) && !reportWasShown) writeReport(ui.model(reportView), report);
    }
}
