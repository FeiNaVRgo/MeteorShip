#include "game/Scenes/RunViews.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>
#include <optional>
#include <utility>

#include <lua.hpp>
#include <sol/sol.hpp>

#include "engine/ECS/Transform.h"
#include "engine/ECS/World.h"
#include "game/Combat/Health.h"
#include "game/Content/Catalog.h"
#include "game/Game.h"
#include "game/Inventory/Inventory.h"
#include "game/Inventory/ItemInfo.h"
#include "game/Inventory/Pickup.h"
#include "game/Run/Shop.h"
#include "game/Run/Waves.h"
#include "game/Screens/DebugOverlay.h"
#include "game/Screens/ItemLook.h"
#include "game/Screens/Ui.h"
#include "game/Ship/Abilities.h"
#include "game/Ship/Controls.h"
#include "ui/Console.h"
#include "ui/Graph/Model.h"
#include "ui/Nuklear/nuklear_config.h"

namespace ms::scenes {
    namespace {
        std::string hex(const nk_color color) { return std::format("#{:02x}{:02x}{:02x}{:02x}", color.r, color.g, color.b, color.a); }

        std::string upper(std::string text) {
            for (auto& letter : text) letter = static_cast<char>(std::toupper(static_cast<unsigned char>(letter)));
            return text;
        }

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

        std::string_view kindName(const screens::CardKind kind) {
            switch (kind) {
                case screens::CardKind::Projectile: return "projectile";
                case screens::CardKind::Modifier: return "modifier";
                case screens::CardKind::Multicast: return "multicast";
                case screens::CardKind::Trigger: return "trigger";
                case screens::CardKind::Utility: return "utility";
                case screens::CardKind::Turret: break;
            }
            return "turret";
        }

        // what the shop's button says when there is no slot for what it sells
        std::string_view noRoomButton(const inventory::ItemKind kind) {
            switch (kind) {
                case inventory::ItemKind::Spell: return "NO SLOT";
                case inventory::ItemKind::Turret: return "NO MOUNT";
            }
            return {};
        }
    }

    void RunViews::open() { hud = game.getUi().show("hud"); }

    void RunViews::close() {
        for (auto* view : {&hud, &shopView, &pauseView, &reportView, &promptView, &loadoutView, &debugView}) {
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
            const auto list = out.table("offers");
            for (std::size_t i = 0; i < offers.size(); ++i) {
                const auto& [item, sold] = offers[i];
                const auto* stocked = catalog.find(item.kind, item.id);
                const std::string kind = stocked ? inventory::describe(*stocked).kind : std::string(inventory::nameOf(item.kind));
                const sf::Sprite* icon = stocked ? stocked->getIcon() : nullptr;
                std::string blocked;
                if (sold) blocked = "SOLD";
                else if (!inventory.hasRoomFor(item.kind)) blocked = noRoomButton(item.kind);
                else if (scrap < item.price) blocked = std::format("NEED {}", item.price);
                const auto colors = screens::colorsOf(screens::kindOf(kind));
                const auto row = list.item(static_cast<int>(i) + 1);
                row.integer("index", static_cast<long long>(i) + 1);
                row.text("name", item.name);
                row.text("kind", upper(kind));
                row.text("line", hex(colors.line));
                row.text("fill", hex(colors.fill));
                row.handle("picture", ui.pictureNumber(icon));
                row.text("button", blocked.empty() ? std::format("BUY {}", item.price) : blocked);
                row.boolean("blocked", !blocked.empty());
            }
            list.resize(static_cast<int>(offers.size()));
            out.text("repair", std::format("Hull repair +{}%", std::lround(run::Shop::RepairFraction * 100.f)));
            const std::string repairBlocked = hull.full()                  ? "FULL"
                                            : scrap < run::Shop::RepairPrice ? std::format("NEED {}", run::Shop::RepairPrice)
                                                                        : "";
            out.text("repair_button", repairBlocked.empty() ? std::format("FIX {}", run::Shop::RepairPrice) : repairBlocked);
            out.boolean("repair_blocked", !repairBlocked.empty());
            out.text("reroll_button", std::format("REROLL {}", shop.rerollPrice()));
            out.boolean("reroll_blocked", scrap < shop.rerollPrice());
            out.text("message", run.shopMessage);
        });
    }

    void RunViews::writeLoadout(screens::Ui& ui) {
        using inventory::SlotAddress;
        using inventory::SlotCollection;
        if (inventory.getVersion() != kindsVersion) {
            kindsVersion = inventory.getVersion();
            spellKinds.clear();
        }
        const auto writeSlot = [&](const ui::graph::TableWriter& slot, const SlotAddress& address) {
            const auto* spell = inventory.spellAt(address);
            slot.boolean("full", spell != nullptr);
            // false, not nil: a nil would be looked up in the mount around the slot (its picture)
            if (const int picture = spell ? ui.pictureNumber(spell->getIcon()) : 0; picture > 0) slot.integer("picture", picture);
            else slot.boolean("picture", false);
            if (spell) {
                auto found = spellKinds.find(spell);
                if (found == spellKinds.end()) {
                    found = spellKinds.emplace(spell, std::string(kindName(screens::kindOf(inventory::describe(*spell).kind)))).first;
                }
                slot.text("kind", found->second);
            } else {
                slot.text("kind", "empty");
            }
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
            const auto mountCount = inventory.turretMountCount();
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
                    const SlotAddress address{SlotCollection::TurretSpell, s, i};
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
            const auto count = inventory.spellSlotCount();
            std::size_t carried = 0;
            for (std::size_t s = 0; s < count; ++s) {
                const SlotAddress address{SlotCollection::SpellInventory, s};
                const auto slot = backpack.item(static_cast<int>(s) + 1);
                slot.text("collection", "backpack");
                slot.integer("index", static_cast<long long>(s) + 1);
                writeSlot(slot, address);
                if (inventory.hasItem(address)) ++carried;
            }
            backpack.resize(static_cast<int>(count));
            out.text("carried", std::format("{}/{}", carried, count));
            // the shop's panel, for a drop over it to count as missed
            if (shop) out.number("shop_left", shop->position.x);
            else out.clear("shop_left");
        });
    }

    void RunViews::drawPickupPrompt(screens::Ui& ui) {
        const inventory::Pickup* pickup = nullptr;
        const engine::ecs::Transform* transform = nullptr;
        if (run.playing() && !ui::Console::isOpen()) {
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
            if (item) model["card"] = ui.itemCardModel(sol::state_view(model.lua_state()), *item);
            else model["card"] = sol::lua_nil;
        }
        const auto center = sf::Vector2f(game.getMainWindow().mapCoordsToPixel(transform->getPosition(), world.getCamera()));
        const bool room = !item || inventory.hasRoomFor(item->kind());
        const auto shop = shopView != 0 ? ui.nodeBounds(shopView, "panel") : std::nullopt;
        writeModel(model, [&](const ui::graph::TableWriter& out) {
            out.number("x", center.x);
            out.number("y", center.y);
            out.text("label", pickup->label.empty() ? std::string_view("it") : std::string_view(pickup->label));
            out.boolean("room", room);
            // the shop's left edge, for the card to keep clear of
            if (shop) out.number("shop_left", shop->position.x);
            else out.clear("shop_left");
        });
    }

    void RunViews::draw(const int bestScore) {
        auto& ui = game.getUi();
        const auto reading = hull();
        writeHud(ui, reading, bestScore);

        // the shop between waves (its controller asks for what is bought through `run`)
        if (keepShown(ui, shopView, "shop", run.shopOpen && run.playing())) writeShop(ui, reading);

        // TAB: every slot, drag and drop (its controller moves and throws through `run`)
        if (keepShown(ui, loadoutView, "loadout", run.loadoutOpen && run.playing())) writeLoadout(ui);

        // F1: the numbers, the chunk tags and the chunk map
        if (keepShown(ui, debugView, "debug", world.debugDraw)) debugOverlay.write(ui.model(debugView), world, game.getMainWindow());
        // "Press E to pick up ..." over the item the ship is next to
        drawPickupPrompt(ui);

        (void)keepShown(ui, pauseView, "pause", run.state == run::CurrentRun::State::Paused);
        // the ship was lost: the report, played out by its controller (it sounds its own
        // ticks and the stamp, and RESTART / MAIN MENU go through `run`)
        const bool reportWasShown = reportView != 0;
        if (keepShown(ui, reportView, "run_report", run.over()) && !reportWasShown) writeReport(ui.model(reportView), report);
    }
}
