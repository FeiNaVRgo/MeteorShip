#include "game/Run/RunSaver.h"

#include <cstddef>
#include <sstream>
#include <utility>

#include "engine/Core/Log.h"
#include "engine/Core/Random.h"
#include "engine/ECS/World.h"
#include "engine/Saves/SavedEntity.h"
#include "game/Content/Catalog.h"
#include "game/Run/Shop.h"
#include "game/Run/WaveSpawner.h"
#include "game/Saves/Profiles.h"
#include "game/Saves/RunState.h"
#include "game/Ship/Traits.h"
#include "game/World/ChunkContent.h"

namespace ms::run {
    RunSaver::RunSaver(engine::World& world, CurrentRun& run, inventory::Inventory& inventory, WaveSpawner& waves, Shop& shop,
                       const content::Catalog& catalog)
        : world(world), run(run), inventory(inventory), waves(waves), shop(shop), catalog(catalog) {
        listParts();
    }

    void RunSaver::listParts() {
        // loaded in this order, after the chunks and the ship; the random stream last, so
        // what follows the load rolls on from where the run was
        parts.add("stats", run.stats)
            .add("scrap", run.scrap)
            .add("scrap_fraction", run.scrapFraction.left)
            .add("counters", run.counts.getCounters())
            .add("waves", [this] { return waves.getDirector().progress(); },
                 [this](const WaveDirector::Progress& saved) { waves.resume(saved); })
            .add("shop", [this] { return shop.state(); }, [this](const Shop::State& saved) { shop.restore(saved); })
            .add("shop_open", run.shopOpen)
            .add("shop_wave", run.shopWave)
            .add("reactor", run.reactor)
            .add("map", [this] { return run.map.save(); }, [this](const SavedStarMap& saved) { run.map.restore(saved); })
            .add("inventory", [this] { return saves::saveInventory(inventory); },
                 [this](const saves::InventorySave& saved) { saves::loadInventory(catalog, saved, inventory); })
            // as std::mt19937_64 writes it
            .add("random",
                 [] {
                     std::ostringstream text;
                     text << engine::core::random().engine();
                     return text.str();
                 },
                 [this](const std::string& saved) {
                     std::istringstream text(saved);
                     engine::core::Random::Engine engine;
                     if (text >> engine) engine::core::random().restore(engine, run.seed);
                 });
    }

    saves::RunSave RunSaver::capture(std::string pilotName) {
        auto& ecs = world.getECS();
        auto& chunks = world.getChunks();
        saves::RunSave saved;
        saved.summary = {.pilot = run.pilotId,
                         .pilotName = std::move(pilotName),
                         .wave = waves.getDirector().waveNumber(),
                         .score = run.stats.score,
                         .time = run.stats.timeSurvived,
                         .savedAt = saves::nowText()};
        saved.pilot = run.pilotId;
        saved.seed = run.seed;
        saved.origin = chunks.getOrigin();
        saved.ship = engine::saves::saveComponents(ecs, run.player);
        saved.parts = parts.save();
        // the world: every chunk filled so far and everything in it
        std::size_t skipped = 0;
        saved.chunks = chunks.exportChunks(ecs, &world::isLeaving, &skipped);
        if (skipped > 0) engine::log::info("Saving the run left out {} things it can't keep", skipped);
        return saved;
    }

    void RunSaver::restore(const saves::RunSave& saved) {
        // every chunk comes back from what was saved of it; the rest is generated as usual
        world.getChunks().importChunks(saved.seed, saved.origin, saved.chunks);
        parts.load(saved.parts);
        // the items are back on the ship before what was saved of it: the time left on an
        // ability goes to one that is there. Nothing is gained, so no on_gain. (The board of a
        // run from before there was one is a fresh one, with the relics on it.)
        auto& ecs = world.getECS();
        (void)run.reactor.hold(originsOf(inventory));
        (void)ship::setItemTraits(ecs, run.player, itemTraits(inventory, run.reactor, catalog.getShapePowers()));
        engine::saves::loadComponents(ecs, run.player, saved.ship);
        ship::applyTraits(ecs, run.player);
        // what follows from the parts
        run.timeCounted = run.stats.timeSurvived;
        run.savedWave = waves.getDirector().waveNumber();
        run.shopOpen = run.shopOpen && !shop.empty();
        engine::log::info("Carrying on the run in slot {}: wave {}, {} chunks", run.slot + 1, run.savedWave, saved.chunks.size());
    }
}
