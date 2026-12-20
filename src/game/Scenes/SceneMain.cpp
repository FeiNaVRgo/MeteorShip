#include "game/Scenes/SceneMain.h"
#include "game/Scenes/lua_run_bindings.h"
#include "game/Run/RunEvents.h"
#include "game/Inventory/InventoryEvents.h"
#include "engine/Saves/SavedEntity.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <exception>
#include <format>
#include <sstream>
#include <utility>
#include <vector>

#include <sol/sol.hpp>

#include "engine/ECS/Body.h"
#include "engine/Spatial/ChunkMember.h"
#include "engine/ECS/Transform.h"
#include "engine/Graphics/FrameCapture.h"
#include "engine/Platform/Steam.h"
#include "engine/Behavior/BehaviorSystem.h"
#include "game/Enemies/Behavior/EnemyContext.h"
#include "engine/Graphics/AnimationSystem.h"
#include "game/Drawing/TintSystem.h"
#include "engine/Graphics/LightingSystem.h"
#include "engine/Physics/CollisionSystem.h"
#include "engine/Physics/MovementSystem.h"
#include "engine/Spatial/ChunkStreamingSystem.h"
#include "engine/Spatial/SpatialIndexSystem.h"
#include "engine/Files/DataPath.h"
#include "engine/Core/Log.h"
#include "engine/Core/Math.h"
#include "engine/Core/Random.h"
#include "game/Saves/Profiles.h"
#include "game/Saves/RunState.h"
#include "game/Saves/Stats.h"
#include "game/Inventory/Spell.h"
#include "game/Inventory/Turret.h"
#include "game/Ship/Abilities.h"
#include "game/Enemies/Enemy.h"
#include "game/Combat/Health.h"
#include "game/Pilots/PilotStats.h"
#include "game/Inventory/Pickup.h"
#include "game/Content/DefinitionLoader.h"
#include "game/Game.h"
#include "game/Saves/Achievements.h"
#include "game/World/Bodies.h"
#include "game/Pilots/Pilots.h"
#include "game/Saves/UnlockRules.h"
#include "game/Saves/Unlocks.h"
#include "game/Screens/OffscreenIndicators.h"
#include "game/Drawing/Actions.h"
#include "game/Drawing/DrawingSystem.h"
#include "game/Drawing/ShaderEffectSystem.h"
#include "game/Enemies/EnemyWeaponSystem.h"
#include "game/Combat/HealthSystem.h"
#include "game/World/CollisionResponse.h"
#include "game/World/GravitySystem.h"
#include "game/Combat/HitResponseSystem.h"
#include "game/Combat/HitSystem.h"
#include "game/Inventory/PickupSystem.h"
#include "game/Ship/AbilitySystem.h"
#include "game/Ship/Controls.h"
#include "game/Ship/PlayerSystem.h"
#include "game/Ship/TurretSystem.h"
#include "game/Combat/ProjectileSystem.h"
#include "game/Combat/Queries.h"
#include "game/World/ChunkContent.h"
#include "game/World/CullingSystem.h"
#include "game/Screens/Ui.h"

namespace ms::scenes {
    namespace {
        // assets/ships/<id>.json
        std::filesystem::path shipPath(const std::string_view id) {
            return engine::files::dataPath("assets/ships/" + std::string(id) + ".json");
        }
    }

    template<typename E, typename Handler>
    void SceneMain::listen(Handler&& handler) {
        connections.emplace_back(game.getEvents().subscribe<E>(std::forward<Handler>(handler)));
    }

    SceneMain::SceneMain(Game& game, std::string name)
        : SceneBase(game, std::move(name)),
          catalog(game.getCatalog()),
          factory(game, world, catalog),
          waves(game, *world, catalog, factory),
          views(game, *world, run, inventory, shop, waves.getDirector(), debugOverlay) {
        registerSystems();
        installMakers();
        shop.setCatalog(catalog.getShopItems());
        // locked things (in this run's save file) never drop and aren't sold
        itemAvailable = [this](const inventory::ItemKind kind, const std::string_view id) { return isAvailable(kind, id); };
        shop.setAvailable(itemAvailable);
        // what the shop offers comes from the "shop" loot table, when there is one
        if (catalog.getLoot().hasTable("shop")) {
            shop.setPicker([this](const std::size_t count) { return pickShopOffers(count); });
        }
        emptyLoadout = inventory.saveLoadout();
        listRunParts();
    }

    void SceneMain::registerSystems() {
        // first, so the chunks are generated, woken and frozen before anything moves
        world->registerSystem<engine::spatial::ChunkStreamingSystem>(world::chunkHooks(
            *world, game.getScripts(), makers, catalog.getChunkGenerators(), catalog.getStructures()));
        world->registerSystem<ship::PlayerSystem>();
        // the pilot's abilities, right after its flying (a dash adds to this step's speed)
        world->registerSystem<ship::AbilitySystem>();
        world->registerSystem<combat::ProjectileSystem>();
        // after the ship and the shots have steered, so the pull comes on top
        world->registerSystem<world::GravitySystem>();
        world->registerSystem<engine::physics::MovementSystem>();
        world->registerSystem<engine::behavior::BehaviorSystem<enemies::behavior::EnemyContext>>();
        world->registerSystem<engine::spatial::SpatialIndexSystem>();
        world->registerSystem<world::CullingSystem>();
        world->registerSystem<engine::physics::CollisionSystem>(
            [&world = *world](const engine::Event::CollisionDetected& event) { return world::resolveCollision(world, event); },
            game.getCollisionDetector());
        world->registerSystem<combat::HitSystem>();
        world->registerSystem<combat::HitResponseSystem>(game.getEvents());
        world->registerSystem<combat::HealthSystem>();
        // the UI says when a click was its own (the loadout, the shop), so the turrets hold fire
        world->registerSystem<ship::TurretSystem>(inventory);
        world->registerSystem<enemies::EnemyWeaponSystem>();
        world->registerSystem<inventory::PickupSystem>([this](const inventory::Pickup& pickup) { return collectPickup(pickup); });
        // presentation: these keep going after game over (see update)
        world->registerSystem<engine::graphics::AnimationSystem>();
        world->registerSystem<drawing::TintSystem>();
        world->registerSystem<drawing::ShaderEffectSystem>();
        world->registerSystem<engine::graphics::LightingSystem>();
        world->registerSystem<drawing::DrawingSystem>();
    }

    void SceneMain::installMakers() {
        factory.registerMakers(makers);
        makers.add(std::string(world::recipe_kind::Body), world::bodyMaker(*world, game.getScripts()));
        world->getServices().provide(makers);
        // a loot table rolled from Lua (rocks, caches): what lies in space rolls by distance
        lootSpawner.roll = [this](const std::string& table, const sf::Vector2f position, const std::optional<int> tier,
                                  const float life) {
            auto context = lootContext(position, true);
            context.tier = tier;
            return factory.spawnLoot(table, position, context, life);
        };
        world->getServices().provide(lootSpawner);
    }

    void SceneMain::subscribe() {
        listen<engine::Event::RemoveEntity>([this](const engine::Event::RemoveEntity& e) { world->getECS().destroyEntity(e.entity); });
        listen<combat::EntityDied>([this](const combat::EntityDied& e) { onEntityDied(e); });
        listen<combat::EntityDamaged>([this](const combat::EntityDamaged& e) { onEntityDamaged(e); });
        listen<combat::PlayerDied>([this](const combat::PlayerDied&) { enterGameOver(); });
        listen<run::WaveStarted>([this](const run::WaveStarted& e) {
            runPilotHook(engine::ecs::NullEntity, e.wave, false);
            checkUnlocks();
        });
        listen<sf::Event::FocusLost>([this](const sf::Event::FocusLost&) {
            if (run.playing() && game.getSettings()->gameplay.pause_unfocused) setPaused(true);
        });
        game.getInput().add(keys, engine::input::LayerPlace::World);
    }

    engine::input::Handled SceneMain::Keys::handle(const sf::Event& event) {
        using engine::input::Handled;
        using Key = sf::Keyboard::Key;
        if (const auto* key = event.getIf<sf::Event::KeyPressed>()) {
            switch (key->code) {
                case Key::F1:
                    scene.world->debugDraw = !scene.world->debugDraw;
                    return Handled::Taken;
                case Key::F2: // final image / scene / glow buffer / bloom / light buffer / normals
                    scene.game.getRenderPipeline().cycleDebugView();
                    return Handled::Taken;
                case Key::F3: // saves this frame's render buffers as PNGs, for tuning
                    scene.captureRequested = true;
                    return Handled::Taken;
                case Key::Escape: // pause while playing, resume while paused; nothing during game over
                    scene.setPaused(scene.run.playing());
                    return Handled::Taken;
                default:
                    break;
            }
        }
        return scene.controlPressed(event) ? Handled::Taken : Handled::Passed;
    }

    bool SceneMain::controlPressed(const sf::Event& event) {
        const auto& controls = game.getControls();
        const bool loadout = controls.pressedBy("loadout", event);
        const bool interact = controls.pressedBy("interact", event);
        if (!run.playing()) return loadout || interact;
        // the loadout: every slot, drag and drop; the game keeps running
        if (loadout) run.loadoutOpen = !run.loadoutOpen;
        // picks up the item the prompt names (on the next step)
        if (interact) {
            if (auto* reach = playerReach()) reach->interactRequested = true;
        }
        return loadout || interact;
    }

    void SceneMain::init() {
        // every run starts from an empty world, whatever the last run left behind
        world->clear();
        game.getRenderPipeline().clearScreenEffects();
        game.startPostEffects();
        simulation.reset();
        views.open();
        installRunApi(game.getScripts().state(), run, inventory, game.getUi());
        run = {}; // nothing of the last run is left

        // the save file and slot the menus chose; a saved run to carry on with, if asked
        auto& setup = game.getRunSetup();
        auto& profiles = game.getProfiles();
        run.profile = profiles.get(setup.profile) ? setup.profile : -1;
        run.slot = run.profile >= 0 && setup.slot >= 0 && setup.slot < saves::SlotCount ? setup.slot : -1;
        if (run.slot < 0) run.profile = -1;
        std::optional<saves::RunSave> resumed;
        if (setup.resume && run.profile >= 0) {
            resumed = profiles.loadRun(run.profile, run.slot);
            if (!resumed) engine::log::warn("No saved run in slot {}; starting a new one", run.slot + 1);
        }
        // Restart (and the next run) start over
        setup.resume = false;
        if (const auto* saveFile = profile()) bestScore = std::max(bestScore, saveFile->bestScore);

        // every run gets its own seed, logged so the run can be played again (L12)
        const std::uint64_t fixedSeed = game.getSettings()->gameplay.seed;
        run.seed = resumed ? resumed->seed : fixedSeed != 0 ? fixedSeed : engine::core::Random::freshSeed();
        engine::core::random().reseed(run.seed);
        engine::log::info("Run seed {}{}", run.seed,
                              resumed ? " (carried on)" : fixedSeed != 0 ? " (fixed in settings.json)" : "");

        if (resumed) setup.pilot = resumed->pilot;
        run.pilotId = choosePilot();
        if (resumed) {
            inventory.restoreLoadout(emptyLoadout); // filled again from the run's parts
        } else {
            equipPilot();
        }
        subscribe();
        createPlayer(!resumed);
        if (resumed) {
            restoreRun(*resumed);
        } else {
            // the chunks are seeded from the run seed and counted from where the ship starts
            auto& chunks = world->getChunks();
            chunks.reset(run.seed, chunks.getGrid().coordOf(playerPosition().value_or(sf::Vector2f{})));
            waves.start();
        }
        // start centred on the ship so enemies spawn around it and the first frame
        // doesn't swoop in from the old view
        updateCamera(0.f, true);

        if (!resumed) {
            if (auto* saveFile = profile()) ++saveFile->runsStarted;
            count(saves::counterKey(saves::counter::Runs, run.pilotId));
            // the slot holds the run from its first moment: Continue starts it over
            saveRun();
        }
        // what the ship starts with counts as found
        markFound(saves::PilotKind, run.pilotId);
        const auto kit = inventory.saveLoadout();
        for (const auto& spell : kit.spells) {
            if (spell) markFound(*spell);
        }
        for (const auto& turret : kit.turrets) {
            if (turret) markFound(*turret);
        }
        checkUnlocks();
    }

    bool SceneMain::isAvailable(const inventory::ItemKind kind, const std::string_view id) const {
        return saves::isAvailable(profile(), inventory::nameOf(kind), id, catalog.lockedHint(kind, id));
    }

    void SceneMain::checkUnlocks() {
        if (run.profile < 0) return;
        (void)saves::checkUnlocks(game.getScripts().state(), game.getProfiles(), run.profile);
        // Steam's achievements go by the same save file (nothing runs without Steam)
        (void)saves::checkAchievements(game.getScripts().state(), game.getProfiles(), run.profile, game.getSteam());
    }

    void SceneMain::announceUnlocks() {
        for (const auto& [index, kind, id] : game.getProfiles().takeNews()) {
            if (index != run.profile) continue;
            std::string name = id;
            if (const auto itemKind = inventory::itemKindNamed(kind)) {
                if (const auto* item = catalog.find(*itemKind, id)) name = item->getName();
            } else if (const auto pilot = pilots::readPilot(game.getScripts().state(), id)) {
                name = pilot->name;
            }
            constexpr float ToastSeconds = 5.f;
            run.toasts.push_back({.text = std::format("UNLOCKED {}: {}", kind, name), .timeLeft = ToastSeconds});
            world->raise(run::Unlocked{.kind = engine::core::Name(kind), .id = engine::core::Name(id)});
        }
    }

    void SceneMain::markFound(const std::string_view kind, const std::string_view id) {
        if (auto* saveFile = profile(); saveFile && !id.empty()) (void)saves::markFound(*saveFile, kind, id);
    }

    void SceneMain::markFound(const inventory::Spell& spell) {
        markFound(inventory::nameOf(inventory::ItemKind::Spell), spell.getId());
    }

    void SceneMain::markFound(const inventory::Turret& turret) {
        markFound(inventory::nameOf(inventory::ItemKind::Turret), turret.getId());
        // its spells came with it
        for (const auto& spell : turret.getSpells()) {
            if (spell) markFound(*spell);
        }
    }

    void SceneMain::markFound(const inventory::Item& item) {
        item.visit([this](const auto& held) { markFound(held); });
    }

    saves::ProfileData* SceneMain::profile() const {
        return run.profile >= 0 ? game.getProfiles().get(run.profile) : nullptr;
    }

    void SceneMain::countPlayTime() {
        auto* saveFile = profile();
        if (!saveFile) return;
        saveFile->playTime += std::max(0.f, run.stats.timeSurvived - run.timeCounted);
        // the pilot's flying time in whole seconds: those crossed since the last call
        const auto whole = [](const float seconds) { return static_cast<int>(std::floor(std::max(0.f, seconds))); };
        saves::addCounter(saveFile->counters, saves::counterKey(saves::counter::Time, run.pilotId),
                          whole(run.stats.timeSurvived) - whole(run.timeCounted));
        run.timeCounted = run.stats.timeSurvived;
    }

    void SceneMain::listRunParts() {
        // loaded in this order, after the chunks and the ship; the random stream last, so
        // what follows the load rolls on from where the run was
        runParts.add("stats", run.stats)
            .add("scrap", run.scrap)
            .add("scrap_fraction", run.scrapFraction.left)
            .add("counters", run.counts.getCounters())
            .add("waves", [this] { return waves.getDirector().progress(); },
                 [this](const run::WaveDirector::Progress& saved) { waves.resume(saved); })
            .add("shop", [this] { return shop.state(); }, [this](const run::Shop::State& saved) { shop.restore(saved); })
            .add("shop_open", run.shopOpen)
            .add("shop_wave", run.shopWave)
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

    saves::RunSave SceneMain::captureRun() {
        auto& ecs = world->getECS();
        auto& chunks = world->getChunks();
        saves::RunSave saved;
        const auto pilot = pilots::readPilot(game.getScripts().state(), run.pilotId);
        saved.summary = {.pilot = run.pilotId,
                         .pilotName = pilot ? pilot->name : run.pilotId,
                         .wave = waves.getDirector().waveNumber(),
                         .score = run.stats.score,
                         .time = run.stats.timeSurvived,
                         .savedAt = saves::nowText()};
        saved.pilot = run.pilotId;
        saved.seed = run.seed;
        saved.origin = chunks.getOrigin();
        saved.ship = engine::saves::saveComponents(ecs, run.player);
        saved.parts = runParts.save();
        // the world: every chunk filled so far and everything in it
        std::size_t skipped = 0;
        saved.chunks = chunks.exportChunks(ecs, &world::isLeaving, &skipped);
        if (skipped > 0) engine::log::info("Saving the run left out {} things it can't keep", skipped);
        return saved;
    }

    void SceneMain::saveRun() {
        if (!profile()) return;
        countPlayTime();
        const auto saved = captureRun();
        if (game.getProfiles().saveRun(run.profile, run.slot, saved)) {
            engine::log::info("Run saved in slot {} (wave {}, {} chunks)", run.slot + 1, saved.summary.wave, saved.chunks.size());
        }
    }

    void SceneMain::restoreRun(const saves::RunSave& saved) {
        // every chunk comes back from what was saved of it; the rest is generated as usual
        world->getChunks().importChunks(saved.seed, saved.origin, saved.chunks);
        engine::saves::loadComponents(world->getECS(), run.player, saved.ship);
        runParts.load(saved.parts);
        // what follows from the parts
        run.timeCounted = run.stats.timeSurvived;
        run.savedWave = waves.getDirector().waveNumber();
        run.shopOpen = run.shopOpen && !shop.empty();
        engine::log::info("Carrying on the run in slot {}: wave {}, {} chunks", run.slot + 1, run.savedWave, saved.chunks.size());
    }

    void SceneMain::recordRunLost() {
        auto* saveFile = profile();
        if (!saveFile) return;
        countPlayTime();
        const auto pilot = pilots::readPilot(game.getScripts().state(), run.pilotId);
        saves::recordRunLost(*saveFile, {.pilot = run.pilotId,
                                         .pilotName = pilot ? pilot->name : run.pilotId,
                                         .wave = waves.getDirector().waveNumber(),
                                         .score = run.stats.score,
                                         .kills = run.stats.kills,
                                         .time = run.stats.timeSurvived,
                                         .scrap = saves::counterValue(run.counts.getCounters(), saves::counter::ScrapCollected),
                                         .lostTo = run.counts.lostTo(),
                                         .endedAt = saves::nowText()});
        // a rule may wait for a lost run (or the records it set)
        checkUnlocks();
        announceUnlocks();
        // the run is over: the slot is free again (and the save file is written)
        game.getProfiles().eraseRun(run.profile, run.slot);
        run.profile = run.slot = -1;
    }

    void SceneMain::count(const std::string_view key, const int amount) {
        run.counts.add(profile(), key, amount);
    }

    void SceneMain::onEntityDamaged(const combat::EntityDamaged& event) {
        if (run.over() || run.player == engine::ecs::NullEntity) return;
        run.counts.damaged(profile(), world->getECS(), run.player, event);
    }

    std::string SceneMain::choosePilot() const {
        const sol::state_view lua(game.getScripts().state());
        const auto& wanted = game.getRunSetup().pilot;
        if (!wanted.empty() && pilots::pilotTable(lua, wanted)) return wanted;
        const auto pilots = pilots::listPilots(lua);
        if (pilots.empty()) {
            engine::log::writeOnce<engine::log::Level::Warn>(
                "no pilots", "No pilots are defined (scripts/lua/pilots); the ship flies without one");
            return {};
        }
        if (!wanted.empty()) engine::log::warn("No pilot '{}'; {} flies instead", wanted, pilots.front().id);
        return pilots.front().id;
    }

    void SceneMain::equipPilot() {
        inventory.restoreLoadout(emptyLoadout);
        const auto pilot = pilots::readPilot(game.getScripts().state(), run.pilotId);
        using inventory::ItemKind;
        catalog.equip(inventory, pilot && pilot->turrets ? *pilot->turrets : catalog.getStartingItems(ItemKind::Turret),
                      pilot && pilot->spells ? *pilot->spells : catalog.getStartingItems(ItemKind::Spell));
    }

    void SceneMain::createPlayer(const bool runStarts) {
        // handling and health come from the ship file, read every run so they can be
        // tuned without rebuilding; then the pilot's stats change them
        const content::DefinitionLoader loader{game.getScripts(), game.getAssetManager()};
        const auto pilot = pilots::readPilot(game.getScripts().state(), run.pilotId);
        const std::string shipId = pilot ? pilot->ship : std::string(pilots::DefaultShip);
        content::ShipDefinition ship;
        try {
            ship = loader.loadShip(shipPath(shipId), inventory::DefaultTurretMountCount);
        } catch (const std::exception& error) {
            if (shipId == pilots::DefaultShip) throw; // no ship at all: nothing to fly
            engine::log::error("{}; {} flies the {} instead", error.what(), pilot->name, pilots::DefaultShip);
            ship = loader.loadShip(shipPath(pilots::DefaultShip), inventory::DefaultTurretMountCount);
        }
        if (pilot) pilots::applyPilotStats(ship, pilot->shipStats);
        run.player = factory.createPlayer(ship, sf::Vector2f(game.getMainWindow().getSize()) / 2.f);
        if (pilot) {
            engine::log::info("{} flies the {}", pilot->name, shipId);
            pilots::attachPilot(*world, game.getScripts().state(), run.player, run.pilotId, runStarts);
        }
    }

    run::LootContext SceneMain::lootContext(const sf::Vector2f position, const bool inSpace) const {
        const auto& chunks = world->getChunks();
        return {.wave = waves.getDirector().waveNumber(),
                .distance = chunks.distanceFromOrigin(chunks.getGrid().coordOf(position)),
                .inSpace = inSpace,
                .tier = std::nullopt,
                .available = &itemAvailable};
    }

    std::vector<inventory::ItemRef> SceneMain::pickShopOffers(const std::size_t count) const {
        std::vector<inventory::ItemRef> picked;
        const auto context = lootContext(playerPosition().value_or(sf::Vector2f{}), false);
        auto& random = engine::core::random();
        // a few tries for every offer, since the table can give the same item twice
        for (std::size_t attempt = 0; attempt < count * 8 && picked.size() < count; ++attempt) {
            for (const auto& drop : catalog.getLoot().roll("shop", context, random)) {
                if (!drop.item) continue; // scrap
                if (picked.size() < count && !std::ranges::contains(picked, *drop.item)) picked.push_back(*drop.item);
            }
        }
        return picked;
    }

    void SceneMain::runPilotHook(const engine::ecs::Entity victim, const int wave, const bool kill) {
        const auto* hooks = world->getECS().tryGetComponent<ship::PilotHooks>(run.player);
        if (!hooks || run.over()) return;
        // a copy: the hook may change the ship's components
        const auto hook = kill ? hooks->onKill : hooks->onWaveStarted;
        if (!hook) return;
        ship::PilotContext context{.world = *world, .ship = run.player, .victim = victim, .wave = wave};
        hook(context);
    }

    void SceneMain::destroy() {
        // left mid-run (or the window closed): the slot keeps the run as it was last
        // saved, and the save file the time played since
        if (profile()) {
            countPlayTime();
            (void)game.getProfiles().save(run.profile);
        }
        connections.clear();
        game.getInput().remove(keys);
        removeRunApi(game.getScripts().state());
        views.close();
        world->clear();
        // the run's entities are all gone, and so are their ecs:state tables
        game.getScripts().forgetEntityState([](engine::ecs::Entity) { return false; });
        run.player = engine::ecs::NullEntity;
        // other scenes draw with the plain window view
        // (sized to the current window, so menus aren't stretched after a resize)
        auto& window = game.getMainWindow();
        window.setView(engine::core::pixelView(sf::Vector2f(window.getSize())));
    }

    combat::Health* SceneMain::playerHealth() const {
        return world->getECS().tryGetComponent<combat::Health>(run.player);
    }

    std::optional<sf::Vector2f> SceneMain::playerPosition() const {
        return combat::positionOf(world->getECS(), run.player);
    }

    inventory::PickupReach* SceneMain::playerReach() const {
        return world->getECS().tryGetComponent<inventory::PickupReach>(run.player);
    }

    void SceneMain::updateCamera(const float elapsedTime, const bool snap) {
        auto& camera = world->getCamera();
        // one world unit per pixel, so resizing shows more of the world instead of stretching it
        camera.setSize(sf::Vector2f(game.getMainWindow().getSize()));

        const auto ship = playerPosition();
        if (!ship) return; // no ship: the camera stays where it last was

        // fraction of the remaining distance closed per second; higher = tighter follow
        constexpr float followRate = 8.f;
        const float blend = snap ? 1.f : std::min(1.f, followRate * elapsedTime);
        camera.setCenter(camera.getCenter() + (*ship - camera.getCenter()) * blend);
    }

    void SceneMain::update(const float elapsedTime) {
        runPendingAction();
        // "Main menu" switched scenes: this scene is torn down, draw nothing more
        if (game.getSceneManager().getCurrentScene() != this) return;
        runShopAction();
        // what was dragged out of the loadout goes into space where it was let go
        for (const auto& [source, releasedAt] : std::exchange(run.requests.thrown, {})) {
            if (run.playing()) throwItem(source, releasedAt);
        }
        announceUnlocks();
        // the Steam overlay opening pauses the run
        const bool overlayOpen = game.getSteam().overlayOpen();
        if (overlayOpen && !run.overlayWasOpen) setPaused(true);
        run.overlayWasOpen = overlayOpen;
        for (auto& toast : run.toasts) toast.timeLeft -= elapsedTime;
        std::erase_if(run.toasts, [](const run::Toast& toast) { return toast.timeLeft <= 0.f; });
        debugOverlay.addFrame(elapsedTime);

        if (run.playing()) {
            simulation.run(elapsedTime, [this](const float deltaTime) {
                step(deltaTime);
                // the ship died (or Escape was pressed) during this step: stop here
                return run.playing();
            });
        } else if (run.over()) {
            // the world is frozen, but explosions, flashes and shader effects still play
            // out and clean up after themselves
            simulation.run(elapsedTime, [this](const float deltaTime) {
                world->getECS().update(deltaTime, engine::ecs::SystemRole::Presentation);
                dispatchWorldEvents();
            });
        }

        // paused and game over keep drawing the frozen world, so the wreck stays on screen
        drawWorld(elapsedTime);
        dispatchWorldEvents();
    }

    void SceneMain::step(const float deltaTime) {
        world->getECS().update(deltaTime);
        debugOverlay.addStep(*world);
        // hits, deaths and removals from this step are handled before the next
        // step, so a destroyed projectile can't hit again in the same frame
        dispatchWorldEvents();
        // ecs:state tables of whatever was removed this step, however it was removed
        auto& entities = world->getECS();
        game.getScripts().forgetEntityState(
            [&entities](const engine::ecs::Entity entity) { return entities.isEntityAlive(entity); });
        if (!run.playing()) return;

        run.stats.timeSurvived += deltaTime;
        if (const auto position = playerPosition()) run.counts.flewTo(profile(), *position);
        // a cleared wave opens the shop; the next wave waits until it is closed
        const auto& director = waves.getDirector();
        if (!run.shopOpen && !shop.empty() && director.betweenWaves() && director.waveNumber() > run.shopWave) openShop();
        // a cleared wave is where the run is saved: nothing of the wave is left, and the
        // shop's offers are in
        if (director.betweenWaves() && director.waveNumber() > run.savedWave) {
            run.savedWave = director.waveNumber();
            count(saves::counter::WavesCleared);
            count(saves::counterKey(saves::counter::WavesCleared, run.pilotId));
            if (auto* saveFile = profile()) saveFile->bestWave = std::max(saveFile->bestWave, run.savedWave);
            checkUnlocks();
            saveRun();
        }
        waves.update(deltaTime, run.shopOpen, run.player);
    }

    void SceneMain::onEntityDied(const combat::EntityDied& event) {
        // the entity is removed by a RemoveEntity queued after this event,
        // so its components can still be read here
        auto& ecs = world->getECS();
        if (!ecs.isEntityAlive(event.entity)) return;
        // copied first: spawning drops and effects adds components
        const auto position = combat::positionOf(ecs, event.entity);
        // the ship: what destroyed it (what last hit it, when the killer can't be named)
        if (event.entity == run.player) run.counts.shipDestroyed(ecs, run.player, event.killer);
        if (const auto* enemy = ecs.tryGetComponent<enemies::Enemy>(event.entity)) {
            // its Lua on_death first, while everything about it can still be read
            enemies::runEnemyHook(*enemy, &enemies::EnemyHooks::onDeath,
                                     {.world = *world, .entity = event.entity, .killer = event.killer});
        }
        // looked up again: the hook may have changed the enemy's components
        if (const auto* enemy = ecs.tryGetComponent<enemies::Enemy>(event.entity); enemy && !run.over()) {
            run.stats.score += enemy->scoreValue;
            ++run.stats.kills;
            // copied: dropping loot adds entities, which may move the enemy's components
            const std::string enemyId = enemy->definitionId;
            run.counts.enemyFell(event.entity, enemyId); // for the shots it fired that are still flying
            const auto* definition = catalog.findEnemy(enemyId);
            // a chunk's enemy drops by how far out it was, a wave's by the wave
            const bool inSpace = ecs.hasComponent<engine::spatial::ChunkMember>(event.entity);
            if (definition && position) factory.dropLoot(*definition, *position, lootContext(*position, inSpace));
            // the pilot's on_kill, while the enemy is still there to look at
            if (event.killer == run.player && run.player != engine::ecs::NullEntity) {
                count(saves::counterKey(saves::counter::Kills, enemyId));
                count(saves::counter::Kills);
                runPilotHook(event.entity, 0, true);
                checkUnlocks();
            }
        }
        // a body the ship broke up (a rock)
        if (const auto* body = ecs.tryGetComponent<engine::ecs::Body>(event.entity);
            body && event.killer == run.player && run.player != engine::ecs::NullEntity && !run.over()) {
            count(saves::counterKey(saves::counter::Destroyed, body->kind));
        }
        // a body's kind may leave something behind (a rock its scrap and smaller rocks)
        world::bodyDied(*world, game.getScripts(), event.entity, event.killer);
    }

    namespace {
        // what the player reads when there is no slot for an item they want to pick up
        std::string noRoomFor(const inventory::Item& item) {
            switch (item.kind()) {
                case inventory::ItemKind::Spell:
                    return "No free spell slot for " + item.getName() + ". Throw something out to make room.";
                case inventory::ItemKind::Turret:
                    return "No free turret mount for " + item.getName() + ". Throw one out to make room.";
            }
            return {};
        }
    }

    bool SceneMain::collectPickup(const inventory::Pickup& pickup) {
        if (pickup.scrap > 0) {
            // the pilot's scrap_gain; what it adds beyond whole pieces is kept for the next one
            const auto* pilot = world->getECS().tryGetComponent<pilots::PilotStats>(run.player);
            const float gain = pilot ? std::max(0.f, pilot->scrapGain) : 1.f;
            const int gained = run.scrapFraction.add(static_cast<float>(pickup.scrap) * gain);
            run.scrap += gained;
            count(saves::counter::ScrapCollected, gained);
            world->raise(inventory::ScrapPickedUp{.entity = run.player, .amount = gained});
            return true;
        }
        // an item: it goes back into the inventory just as it was thrown out
        if (!pickup.item) return false;
        const auto& item = *pickup.item;
        if (!inventory.store(item)) {
            game.getUi().showMessage(noRoomFor(item));
            return false;
        }
        markFound(item);
        count(saves::counter::ItemsPickedUp);
        game.getUi().showMessage("Picked up " + item.getName() + ".");
        world->raise(inventory::ItemPickedUp{.entity = run.player});
        engine::log::info("Picked up {}", item.getName());
        return true;
    }

    void SceneMain::throwItem(const inventory::SlotAddress& source, const sf::Vector2f releasedAt) {
        if (!run.playing()) return;
        const auto ship = playerPosition();
        if (!ship || combat::isDead(world->getECS(), run.player)) return;
        const auto aim = game.getMainWindow().mapPixelToCoords(sf::Vector2i(releasedAt), world->getCamera());
        auto direction = aim - *ship;
        direction = direction.lengthSquared() > 1.f ? direction.normalized() : sf::Vector2f{0.f, -1.f};
        // it leaves from just outside the hull and glides towards the mouse
        constexpr float throwOffset = 28.f;
        const auto start = *ship + direction * throwOffset;
        const auto* reach = playerReach();
        const auto velocity = direction * (reach ? reach->tuning : inventory::PickupTuning{}).throwSpeed;

        auto item = inventory.take(source);
        if (!item) return;
        game.getUi().showMessage("Threw out " + item->getName() + ". Fly close and press E to pick it up again.");
        world->raise(inventory::ItemThrown{.entity = factory.spawnItem(std::move(*item), start, velocity)});
    }

    void SceneMain::enterGameOver() {
        if (run.over()) return;
        run.state = State::GameOver;
        simulation.reset();
        engine::log::info("Player ship destroyed: score {}, {} kills, survived {}, wave {}", run.stats.score, run.stats.kills,
                              screens::formatTime(run.stats.timeSurvived), waves.getDirector().waveNumber());
        run.newBestScore = run.stats.score > bestScore;
        bestScore = std::max(bestScore, run.stats.score);
        views.setReport(reportOf(game, run, waves.getDirector().waveNumber()));
        recordRunLost();
    }

    void SceneMain::setPaused(const bool paused) {
        if (paused && run.playing()) {
            run.state = State::Paused;
        } else if (!paused && run.state == State::Paused) {
            run.state = State::Playing;
            // don't make up for the paused time with a burst of steps
            simulation.reset();
        }
    }

    void SceneMain::openShop() {
        run.shopOpen = true;
        run.shopWave = waves.getDirector().waveNumber();
        shop.open(engine::core::random().engine());
        run.shopMessage.clear();
        world->raise(run::ShopOpened{.wave = run.shopWave});
        engine::log::info("Wave {} cleared; shop open with {} scrap", run.shopWave, run.scrap);
    }

    bool SceneMain::deliver(const run::ShopItem& item) {
        // a turret comes with its usual spells loaded
        const auto* bought = catalog.find(item.kind, item.id);
        if (!bought || !inventory.store(*bought)) return false;
        markFound(*bought);
        return true;
    }

    void SceneMain::runShopAction() {
        if (!run.requests.shop) return;
        const auto action = *std::exchange(run.requests.shop, std::nullopt);
        if (!run.shopOpen || !run.playing()) return;

        using Kind = run::ShopAction::Kind;
        switch (action.kind) {
            case Kind::Buy: {
                if (!shop.canBuy(action.offer, run.scrap)) return;
                const auto& item = shop.getOffers()[action.offer].item;
                if (!deliver(item)) {
                    run.shopMessage = "No room for " + item.name;
                    return;
                }
                run.shopMessage = "Bought " + item.name;
                engine::log::info("Bought {} for {} scrap", item.name, item.price);
                shop.buy(action.offer, run.scrap);
                count(saves::counter::ItemsBought);
                count(saves::counter::ScrapSpent, item.price);
                world->raise(run::ItemBought{.price = item.price});
                break;
            }
            case Kind::Repair: {
                auto* health = playerHealth();
                if (!health || run.scrap < run::Shop::RepairPrice || health->dead || health->current >= health->max) return;
                health->heal(health->max * run::Shop::RepairFraction);
                run.scrap -= run::Shop::RepairPrice;
                count(saves::counter::Repairs);
                count(saves::counter::ScrapSpent, run::Shop::RepairPrice);
                run.shopMessage = "Hull repaired";
                // on the ship, so a repair can glow on it
                world->raise(run::HullRepaired{.entity = run.player});
                break;
            }
            case Kind::Reroll: {
                const int price = shop.rerollPrice();
                if (shop.reroll(run.scrap, engine::core::random().engine())) {
                    run.shopMessage.clear();
                    count(saves::counter::Rerolls);
                    count(saves::counter::ScrapSpent, price);
                }
                break;
            }
            case Kind::Close:
                run.shopOpen = false;
                // what was bought is kept, should the run be left before the next wave ends
                saveRun();
                break;
        }
    }

    void SceneMain::runPendingAction() {
        using run::MenuAction;
        switch (std::exchange(run.requests.menu, MenuAction::None)) {
            case MenuAction::None:
                break;
            case MenuAction::Resume:
                setPaused(false);
                break;
            case MenuAction::Restart:
                destroy();
                init();
                break;
            case MenuAction::MainMenu:
                game.getSceneManager().changeScene("main_menu");
                break;
        }
    }

    void SceneMain::drawWorld(const float elapsedTime) {
        auto& window = game.getMainWindow();
        auto& pipeline = game.getRenderPipeline();
        updateCamera(elapsedTime, false);
        pipeline.update(elapsedTime);
        // Lua's effects.every_frame functions, e.g. to drive a shader from the ship's health
        drawing::runFrameHooks(game, elapsedTime);

        // the world goes into the pipeline's targets and comes out post-processed;
        // the indicators (and later the UI) are drawn onto the window over it
        if (pipeline.begin(window.getSize(), world->getCamera())) {
            // space: look.json's "sky" shader, or plain points without one
            std::optional<engine::graphics::ShaderEffect> sky;
            if (const auto& spec = game.getLook().sky) {
                sky = drawing::makeShaderEffect(game.getAssetManager(), spec->name, 0.f, spec->uniforms);
            }
            starfield.draw(pipeline.scene(), world->getCamera(), sky ? &*sky : nullptr, pipeline.time(), run.seed);
            world->getECS().render();
            pipeline.present(window);
            if (std::exchange(captureRequested, false)) {
                engine::graphics::captureFrame(window, pipeline, game.getSaveDirs().screenshots);
            }
        }
        window.setView(world->getCamera());
        drawEnemyIndicators();
    }

    void SceneMain::drawEnemyIndicators() {
        indicatorPositions.clear();
        if (!game.getSettings()->gameplay.offscreen_markers) return;
        // not the frozen ones out in loaded chunks
        world->getECS().view<enemies::Enemy, engine::ecs::Transform>(engine::ecs::exclude<engine::spatial::Dormant>).each(
            [this](const engine::ecs::Entity, const enemies::Enemy&, const engine::ecs::Transform& transform) {
                indicatorPositions.push_back(transform.getPosition());
            });
        screens::drawOffscreenIndicators(game.getMainWindow(), world->getCamera(), indicatorPositions);
    }

    void SceneMain::drawUI() { views.draw(bestScore); }

    void SceneMain::dispatchWorldEvents() {
        world->getEventDispatcher().drainInto(game.getEvents());
    }
}
