#include "game/Scenes/SceneMain.h"
#include "game/Scenes/lua_run_bindings.h"
#include "game/Run/MapSurvey.h"
#include "game/Run/RunEvents.h"
#include "game/Scenes/StatIcons.h"
#include "game/Inventory/InventoryEvents.h"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <format>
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
#include "game/Drawing/BoltSystem.h"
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
#include "game/Saves/Stats.h"
#include "game/Ship/Abilities.h"
#include "game/Enemies/Enemy.h"
#include "game/Combat/BurningSystem.h"
#include "game/Combat/Health.h"
#include "game/Inventory/Pickup.h"
#include "game/Content/DefinitionLoader.h"
#include "game/Game.h"
#include "game/World/Bodies.h"
#include "game/Pilots/Pilots.h"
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
#include "game/Combat/SlowSystem.h"
#include "game/Inventory/PickupSystem.h"
#include "game/Ship/AbilitySystem.h"
#include "game/Ship/DroneSystem.h"
#include "game/Ship/TraitSystem.h"
#include "game/Combat/ProjectileSpawner.h"
#include "game/Inventory/Payload.h"
#include "game/Ship/Controls.h"
#include "game/Ship/PlayerSystem.h"
#include "game/Ship/Traits.h"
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
          saveFile(run, game.getProfiles(), catalog, game.getScripts().state(), game.getSteam()),
          saver(*world, run, inventory, waves, shop, catalog),
          views(game, *world, run, inventory, catalog, shop, waves.getDirector(), debugOverlay) {
        registerSystems();
        installMakers();
        shop.setCatalog(catalog.getShopItems());
        // what is locked (in this run's save file) never drops and isn't sold, nor what the ship
        // has already, of a kind it takes only one of each
        itemAvailable = [this](const inventory::ItemKind kind, const std::string_view id) {
            return saveFile.isAvailable(kind, id) && inventory.takesAnother(kind, id);
        };
        shop.setAvailable(itemAvailable);
        // what the shop offers comes from the "shop" loot table, when there is one
        if (catalog.getLoot().hasTable("shop")) {
            shop.setPicker([this](const std::size_t count) { return pickShopOffers(count); });
        }
    }

    void SceneMain::registerSystems() {
        // first, so the chunks are generated, woken and frozen before anything moves
        world->registerSystem<engine::spatial::ChunkStreamingSystem>(world::chunkHooks(
            *world, game.getScripts(), makers, catalog.getChunkGenerators(), catalog.getStructures()));
        world->registerSystem<combat::SlowSystem>(); // before anything goes at its pace
        world->registerSystem<ship::PlayerSystem>();
        // the pilot's abilities, right after its flying (a dash adds to this step's speed)
        world->registerSystem<ship::AbilitySystem>();
        world->registerSystem<ship::TraitSystem>();
        world->registerSystem<ship::DroneSystem>();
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
        world->registerSystem<combat::BurningSystem>();
        world->registerSystem<combat::HealthSystem>();
        // the UI says when a click was its own (the loadout, the shop), so the turrets hold fire
        world->registerSystem<ship::TurretSystem>(inventory);
        world->registerSystem<enemies::EnemyWeaponSystem>();
        world->registerSystem<inventory::PickupSystem>([this](const inventory::Pickup& pickup) { return collectPickup(pickup); });
        // presentation: these keep going after game over (see update)
        world->registerSystem<engine::graphics::AnimationSystem>();
        world->registerSystem<drawing::TintSystem>();
        world->registerSystem<drawing::BoltSystem>();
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
        // a spell cast from Lua by its id (a drone's shots, a relic's mines)
        spellCaster.cast = [this](const std::string& id, const engine::ecs::Entity owner, const sf::Vector2f from, const float angle) {
            const auto* spell = catalog.find<inventory::Spell>(id);
            const auto shot = spell ? inventory::shotOf(*spell) : std::nullopt;
            if (!shot) {
                engine::log::writeOnce<engine::log::Level::Warn>("cast " + id, "world:cast: no spell '{}' that makes a shot by itself", id);
                return engine::ecs::Entity{engine::ecs::NullEntity};
            }
            return combat::castSpell(*world, owner, from, angle, 1.f, *shot);
        };
        world->getServices().provide(spellCaster);
    }

    void SceneMain::subscribe() {
        listen<engine::Event::RemoveEntity>([this](const engine::Event::RemoveEntity& e) { world->getECS().destroyEntity(e.entity); });
        listen<combat::EntityDied>([this](const combat::EntityDied& e) { onEntityDied(e); });
        listen<combat::EntityDamaged>([this](const combat::EntityDamaged& e) { onEntityDamaged(e); });
        listen<combat::PlayerDied>([this](const combat::PlayerDied&) { enterGameOver(); });
        listen<run::WaveStarted>([this](const run::WaveStarted& e) {
            if (!run.over()) ship::runTraits(*world, run.player, &ship::Trait::onWaveStarted, engine::ecs::NullEntity, e.wave);
            saveFile.checkUnlocks();
        });
        // the pilot's and the items' on_<event>, for whatever is published
        connections.emplace_back(game.getEvents().subscribeAll([this](const engine::EventType& type, const void* event) {
            if (!run.over()) ship::tellTraits(*world, run.player, type, event);
        }));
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
        const bool map = controls.pressedBy("map", event);
        const bool minimap = controls.pressedBy("minimap", event);
        const bool zoomIn = controls.pressedBy("map_zoom_in", event), zoomOut = controls.pressedBy("map_zoom_out", event);
        const bool waypoint = controls.pressedBy("waypoint", event);
        const bool any = loadout || interact || map || minimap || zoomIn || zoomOut || waypoint;
        if (!run.playing()) return any;
        // the loadout: every slot, drag and drop; the game keeps running
        if (loadout) {
            run.loadoutOpen = !run.loadoutOpen;
            run.reactorOpen = false; // it is over the loadout, and goes with it
            run.mapOpen = false;
        }
        // the map screen, over everything else
        if (map) {
            run.mapOpen = !run.mapOpen;
            run.loadoutOpen = run.reactorOpen = false;
        }
        auto& mapSettings = game.getSettings()->map;
        if (minimap) mapSettings.minimap = !mapSettings.minimap;
        if (zoomIn || zoomOut) mapSettings.zoom = std::clamp(mapSettings.zoom + (zoomIn ? 1 : -1), 1, 8);
        if (const auto position = waypoint ? playerPosition() : std::nullopt) {
            game.getUi().showMessage(run.map.addWaypoint({.name = {}, .color = {}, .at = *position})
                                         ? run.map.getWaypoints().back().name + " is on the map."
                                         : "The map has no room for more waypoints.");
        }
        // picks up the item the prompt names (on the next step)
        if (interact) {
            if (auto* reach = playerReach()) reach->interactRequested = true;
        }
        return any;
    }

    void SceneMain::init() {
        // every run starts from an empty world, whatever the last run left behind
        world->clear();
        game.getRenderPipeline().clearScreenEffects();
        game.startPostEffects();
        simulation.reset();
        views.open();
        installRunApi(game.getScripts().state(), run, inventory, game.getUi(), *world);
        run = {}; // nothing of the last run is left
        traitsFor.reset();

        // the save file and slot the menus chose; a saved run to carry on with, if asked
        auto& setup = game.getRunSetup();
        saveFile.choose(setup);
        const auto resumed = setup.resume ? saveFile.loadRun() : std::nullopt;
        // Restart (and the next run) start over
        setup.resume = false;
        if (const auto* saved = saveFile.data()) bestScore = std::max(bestScore, saved->bestScore);

        // every run gets its own seed, logged so the run can be played again (L12)
        const std::uint64_t fixedSeed = game.getSettings()->gameplay.seed;
        run.seed = resumed ? resumed->seed : fixedSeed != 0 ? fixedSeed : engine::core::Random::freshSeed();
        engine::core::random().reseed(run.seed);
        engine::log::info("Run seed {}{}", run.seed,
                              resumed ? " (carried on)" : fixedSeed != 0 ? " (fixed in settings.json)" : "");

        if (resumed) setup.pilot = resumed->pilot;
        run.pilotId = choosePilot();
        // empty at the start of every run, so purchases and pickups don't carry over into it
        inventory.clear();
        if (!resumed) equipPilot(); // a carried on run fills it from its parts
        subscribe();
        createPlayer(!resumed);
        if (resumed) {
            // (a run from before there was a map has none of it: it starts in the middle of its first chunk)
            run.map.start = world->getChunks().getGrid().boundsOf(resumed->origin).getCenter();
            saver.restore(*resumed);
        } else {
            // the chunks are seeded from the run seed and counted from where the ship starts
            auto& chunks = world->getChunks();
            run.map.start = playerPosition().value_or(sf::Vector2f{});
            chunks.reset(run.seed, chunks.getGrid().coordOf(run.map.start));
            waves.start();
        }
        // start centred on the ship so enemies spawn around it and the first frame
        // doesn't swoop in from the old view
        updateCamera(0.f, true);

        if (!resumed) {
            saveFile.recordStart();
            // the slot holds the run from its first moment: Continue starts it over
            saveRun();
        }
        // what the ship starts with counts as found
        saveFile.markPilotFound();
        saveFile.markFound(inventory);
        saveFile.checkUnlocks();
    }

    void SceneMain::announceUnlocks() {
        constexpr float ToastSeconds = 5.f;
        for (const auto& [kind, id, name] : saveFile.takeNews()) {
            run.toasts.push_back({.text = std::format("UNLOCKED {}: {}", kind, name), .timeLeft = ToastSeconds});
            world->raise(run::Unlocked{.kind = engine::core::Name(kind), .id = engine::core::Name(id)});
        }
    }

    void SceneMain::saveRun() {
        if (!saveFile.data()) return;
        // what the ship got this very step: its on_gain runs now, not never (a load runs none)
        updateItemTraits();
        saveFile.saveRun(saver.capture(saveFile.pilotName()));
    }

    void SceneMain::onEntityDamaged(const combat::EntityDamaged& event) {
        if (run.over() || run.player == engine::ecs::NullEntity) return;
        run.counts.damaged(saveFile.data(), world->getECS(), run.player, event);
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
        const auto pilot = pilots::readPilot(game.getScripts().state(), run.pilotId);
        catalog.equip(inventory, pilot && pilot->loadout ? *pilot->loadout : catalog.getStartingItems());
    }

    void SceneMain::createPlayer(const bool runStarts) {
        // handling and health come from the ship file, read every run so they can be
        // tuned without rebuilding; then the pilot and the items change them
        const content::DefinitionLoader loader{game.getScripts(), game.getAssetManager()};
        const auto mounts = inventory.slotCount(inventory::ItemKind::Turret);
        const auto pilot = pilots::readPilot(game.getScripts().state(), run.pilotId);
        const std::string shipId = pilot ? pilot->ship : std::string(pilots::DefaultShip);
        content::ShipDefinition ship;
        try {
            ship = loader.loadShip(shipPath(shipId), mounts);
        } catch (const std::exception& error) {
            if (shipId == pilots::DefaultShip) throw; // no ship at all: nothing to fly
            engine::log::error("{}; {} flies the {} instead", error.what(), pilot->name, pilots::DefaultShip);
            ship = loader.loadShip(shipPath(pilots::DefaultShip), mounts);
        }
        run.player = factory.createPlayer(ship, sf::Vector2f(game.getMainWindow().getSize()) / 2.f);
        if (pilot) {
            engine::log::info("{} flies the {}", pilot->name, shipId);
            pilots::attachPilot(world->getECS(), game.getScripts().state(), run.player, run.pilotId);
        }
        if (!runStarts) return; // the saver puts the items back first
        // what it starts with is all there before the first on_start (the pilot's) and on_gain
        (void)run.reactor.hold(run::originsOf(inventory));
        (void)ship::setItemTraits(world->getECS(), run.player, run::itemTraits(inventory, run.reactor, catalog.getShapePowers()));
        traitsFor = {inventory.getVersion(), run.reactorChanges};
        ship::runTraits(*world, run.player, &ship::Trait::onGain);
    }

    void SceneMain::updateItemTraits() {
        const std::pair now{inventory.getVersion(), run.reactorChanges};
        if (traitsFor == now) return;
        // a relic it just got goes on the board before it counts
        if (!traitsFor || traitsFor->first != now.first) (void)run.reactor.hold(run::originsOf(inventory));
        traitsFor = now;
        const auto changes = ship::setItemTraits(world->getECS(), run.player,
                                                 run::itemTraits(inventory, run.reactor, catalog.getShapePowers()));
        ship::runChanges(*world, run.player, changes);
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

    void SceneMain::destroy() {
        saveFile.leave(); // mid-run, or the window closed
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

        if (run.playing() && run.mapOpen && game.getSettings()->map.pause) {
            simulation.reset(); // it stands still, and doesn't make up for that afterwards
        } else if (run.playing()) {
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
        updateItemTraits(); // what was bought, picked up or moved since
        shop.setBargain(ship::statsOf(world->getECS(), run.player).bargain);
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
        if (const auto position = playerPosition()) run.counts.flewTo(saveFile.data(), *position);
        lookAround(deltaTime);
        // a cleared wave opens the shop; the next wave waits until it is closed
        const auto& director = waves.getDirector();
        if (!run.shopOpen && !shop.empty() && director.betweenWaves() && director.waveNumber() > run.shopWave) openShop();
        // a cleared wave is where the run is saved: nothing of the wave is left, and the
        // shop's offers are in
        if (director.betweenWaves() && director.waveNumber() > run.savedWave) {
            run.savedWave = director.waveNumber();
            saveFile.recordWaveCleared(run.savedWave);
            saveRun();
        }
        waves.update(deltaTime, run.shopOpen, run.player);
    }

    void SceneMain::lookAround(const float deltaTime) {
        run.surveyIn -= deltaTime;
        if (run.surveyIn > 0.f) return;
        run.surveyIn = run::SurveyEvery;
        for (const auto& id : run::survey(*world, run.map, engine::core::visibleArea(world->getCamera()))) {
            game.getUi().showMessage(structureName(catalog, id) + " found. It is on the map now.");
        }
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
            // the pilot's and the items' on_kill, while the enemy is still there to look at
            if (event.killer == run.player && run.player != engine::ecs::NullEntity) {
                saveFile.count(saves::counterKey(saves::counter::Kills, enemyId));
                saveFile.count(saves::counter::Kills);
                ship::runTraits(*world, run.player, &ship::Trait::onKill, event.entity);
                saveFile.checkUnlocks();
            }
        }
        // a body the ship broke up (a rock)
        if (const auto* body = ecs.tryGetComponent<engine::ecs::Body>(event.entity);
            body && event.killer == run.player && run.player != engine::ecs::NullEntity && !run.over()) {
            saveFile.count(saves::counterKey(saves::counter::Destroyed, body->kind));
        }
        // a body's kind may leave something behind (a rock its scrap and smaller rocks)
        world::bodyDied(*world, game.getScripts(), event.entity, event.killer);
    }

    bool SceneMain::collectPickup(const inventory::Pickup& pickup) {
        if (pickup.scrap > 0) {
            // its scrap_gain; what that adds beyond whole pieces is kept for the next one
            const float gain = ship::statsOf(world->getECS(), run.player).scrapGain;
            const int gained = run.scrapFraction.add(static_cast<float>(pickup.scrap) * gain);
            run.scrap += gained;
            saveFile.count(saves::counter::ScrapCollected, gained);
            world->raise(inventory::ScrapPickedUp{.entity = run.player, .amount = gained});
            return true;
        }
        // an item: it goes back into the inventory just as it was thrown out
        if (!pickup.item) return false;
        const auto& item = *pickup.item;
        if (const auto refusal = inventory.whyNot(item)) {
            game.getUi().showMessage(refusal->message);
            return false;
        }
        (void)inventory.store(item);
        saveFile.markFound(item);
        saveFile.count(saves::counter::ItemsPickedUp);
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
        saveFile.recordLost(waves.getDirector().waveNumber());
        announceUnlocks(); // while it is still this run's save file
        saveFile.eraseRun();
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

    void SceneMain::runShopAction() {
        if (!run.requests.shop) return;
        const auto action = *std::exchange(run.requests.shop, std::nullopt);
        if (!run.shopOpen || !run.playing()) return;

        using Kind = run::ShopAction::Kind;
        switch (action.kind) {
            case Kind::Buy: {
                if (!shop.canBuy(action.offer, run.scrap)) return;
                const auto& item = shop.getOffers()[action.offer].item;
                const int price = shop.asking(item.price);
                const auto* bought = catalog.find(item.kind, item.id);
                if (!bought) return;
                if (const auto refusal = inventory.whyNot(*bought)) {
                    run.shopMessage = refusal->message;
                    return;
                }
                // a turret comes with its usual spells loaded
                (void)inventory.store(*bought);
                saveFile.markFound(*bought);
                run.shopMessage = "Bought " + item.name;
                engine::log::info("Bought {} for {} scrap", item.name, price);
                shop.buy(action.offer, run.scrap);
                saveFile.count(saves::counter::ItemsBought);
                saveFile.count(saves::counter::ScrapSpent, price);
                world->raise(run::ItemBought{.price = price});
                break;
            }
            case Kind::Repair: {
                auto* health = playerHealth();
                const int price = shop.asking(run::Shop::RepairPrice);
                if (!health || run.scrap < price || health->dead || health->current >= health->max) return;
                health->heal(health->max * run::Shop::RepairFraction);
                run.scrap -= price;
                saveFile.count(saves::counter::Repairs);
                saveFile.count(saves::counter::ScrapSpent, price);
                run.shopMessage = "Hull repaired";
                // on the ship, so a repair can glow on it
                world->raise(run::HullRepaired{.entity = run.player});
                break;
            }
            case Kind::Reroll: {
                const int price = shop.rerollPrice();
                if (shop.reroll(run.scrap, engine::core::random().engine())) {
                    run.shopMessage.clear();
                    saveFile.count(saves::counter::Rerolls);
                    saveFile.count(saves::counter::ScrapSpent, price);
                }
                break;
            }
            case Kind::Link:
            case Kind::Socket: {
                auto& reactor = run.reactor;
                const bool link = action.kind == Kind::Link;
                const int price = shop.asking(link ? reactor.linkPrice() : reactor.socketPrice());
                if (run.scrap < price) return;
                run.scrap -= price;
                ++(link ? reactor.spareLinks : reactor.spareSockets);
                ++(link ? reactor.linksBought : reactor.socketsBought);
                run.shopMessage = link ? "Bought a link for the reactor" : "Bought a socket for the reactor";
                saveFile.count(saves::counter::ScrapSpent, price);
                world->raise(run::ItemBought{.price = price});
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
