#include "game/SceneLogic/Scenes/SceneMain.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <format>
#include <cstdint>
#include <stdexcept>
#include <utility>

#include "engine/Components/ChunkMember.h"
#include "game/Components/Enemy.h"
#include "game/Components/Health.h"
#include "engine/Components/Obstacle.h"
#include "game/Components/Pickup.h"
#include "game/Components/Projectile.h"
#include "engine/Components/Rigidbody.h"
#include "engine/Components/Transform.h"
#include "game/Content/DefinitionLoader.h"
#include "game/Game.h"
#include "game/Graphics/OffscreenIndicators.h"
#include "engine/Systems/Behavior/BehaviorSystem.h"
#include "engine/Systems/Drawing/AnimationSystem.h"
#include "game/Systems/Drawing/Actions.h"
#include "game/Systems/Drawing/DrawingSystem.h"
#include "engine/Systems/Drawing/LightingSystem.h"
#include "game/Systems/Drawing/ShaderEffectSystem.h"
#include "game/Systems/Enemy/EnemyWeaponSystem.h"
#include "game/Systems/Health/HealthSystem.h"
#include "game/Systems/Physics/CollisionResponseSystem.h"
#include "engine/Systems/Physics/CollisionSystem.h"
#include "game/Systems/Physics/HitResponseSystem.h"
#include "game/Systems/Physics/HitSystem.h"
#include "engine/Systems/Physics/MovementSystem.h"
#include "game/Systems/Pickup/PickupSystem.h"
#include "game/Systems/Player/PlayerSystem.h"
#include "game/Systems/Player/TurretSystem.h"
#include "game/Systems/Projectiles/ProjectileSystem.h"
#include "game/Systems/Queries.h"
#include "game/Systems/Spatial/ChunkSystem.h"
#include "game/Systems/Spatial/CullingSystem.h"
#include "engine/Systems/Spatial/SpatialIndexSystem.h"
#include "engine/UI/Console.h"
#include "game/UI/ItemCard.h"
#include "engine/Utility/DataPath.h"
#include "engine/Utility/Log.h"
#include "engine/Utility/Random.h"
#include "engine/nuklear_config.h"

namespace ms::scene_logic::scenes {
    namespace {
        // Draws the frame once per render view (scene, glow buffer, bloom, final) and
        // saves each as <folder>/frame_<time>_<view>.png. The window is left showing
        // the view that was selected before.
        void captureFrame(sf::RenderWindow& window, engine::graphics::RenderPipeline& pipeline,
                          const std::filesystem::path& folder) {
            using View = engine::graphics::RenderPipeline::DebugView;
            if (folder.empty()) {
                engine::logging::warn("no screenshots folder, frame not captured");
                return;
            }
            std::error_code error;
            std::filesystem::create_directories(folder, error);
            const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();
            const auto selected = pipeline.debugView();
            sf::Texture grab(window.getSize());
            constexpr std::pair<View, const char*> views[] = {
                {View::Scene, "scene"}, {View::Emissive, "emissive"}, {View::Bloom, "bloom"},
                {View::Light, "light"}, {View::Normals, "normals"}, {View::Final, "final"}};
            for (const auto& [view, name] : views) {
                while (pipeline.debugView() != view) pipeline.cycleDebugView();
                pipeline.present(window);
                grab.update(window);
                const auto file = folder / std::format("frame_{}_{}.png", stamp, name);
                if (!grab.copyToImage().saveToFile(file)) engine::logging::error("could not save {}", file.string());
            }
            while (pipeline.debugView() != selected) pipeline.cycleDebugView();
            pipeline.present(window);
            engine::logging::info("frame captured to {}", (folder / std::format("frame_{}_*.png", stamp)).string());
        }
    }

    namespace {
        constexpr auto shipConfigPath = "assets/ships/player_ship.json";
        constexpr auto waveFilePath = "assets/waves/default.json";

        // used when the wave file can't be read: one endless ring wave of the first enemy
        WavePlan fallbackWavePlan(const std::string& enemy) {
            WavePlan plan;
            plan.waves.push_back(Wave{
                .entries = {WaveEntry{.enemy = enemy, .count = 8, .delay = 0.f, .interval = 0.5f,
                                      .spawn = SpawnPattern::Ring}},
                .pause = 2.f});
            return plan;
        }
    }

    template<typename E, typename Handler>
    void SceneMain::listen(Handler&& handler) {
        connections.emplace_back(game.getEvents().subscribe<E>(std::forward<Handler>(handler)));
    }

    SceneMain::SceneMain(Game& game, std::string name)
        : SceneBase(game, std::move(name)),
          catalog(Catalog::load(content::DefinitionLoader{game.getScripts(), game.getAssetManager()}, inventory)),
          factory(game, world, catalog),
          bestScore(game.getSaveDirs().saves),
          hud(menuButtonSkin()) {
        registerSystems();
        // Lua's world:spawn_enemy (summoners, enemies that split on death...); full health,
        // facing the ship. Logged and NullEntity when the id is unknown or it fails.
        world->setEnemySpawner([this](const std::string& id, const sf::Vector2f position) -> engine::ecs::Entity {
            const auto* definition = catalog.findEnemy(id);
            if (!definition) {
                engine::logging::writeOnce<engine::logging::Level::Warn>("spawn_enemy " + id, "spawn_enemy: no enemy '{}'", id);
                return engine::ecs::NullEntity;
            }
            const auto* ship = playerTransform();
            try {
                return factory.createEnemy(*definition, position, 1.f,
                                           ship ? std::optional(ship->getPosition()) : std::nullopt);
            } catch (const std::exception& error) {
                engine::logging::writeOnce<engine::logging::Level::Error>("spawn_enemy failed " + id, "spawn_enemy '{}' failed: {}",
                                                          id, error.what());
                return engine::ecs::NullEntity;
            }
        });
        // Lua's world:spawn_obstacle, chunk generators and structures; NullEntity for an unknown id
        world->setObstacleSpawner([this](const std::string& id, const sf::Vector2f position,
                                         const engine::components::ObstaclePlacement& placement) -> engine::ecs::Entity {
            const auto* definition = catalog.findObstacle(id);
            if (!definition) {
                engine::logging::writeOnce<engine::logging::Level::Warn>("unknown obstacle " + id, "Unknown obstacle '{}'", id);
                return engine::ecs::NullEntity;
            }
            return factory.createObstacle(*definition, position, placement);
        });
        // Lua's world:spawn_scrap (chunk generators' caches, scripted rewards)
        world->setScrapSpawner([this](const int value, const sf::Vector2f position, const float life) {
            return factory.spawnScrap(value, position, life);
        });
        ui.root = std::make_unique<engine::ui::UINode>();
        inventoryPanel.build(*ui.root);
        // an item dragged out of the inventory is thrown into space towards the mouse
        inventoryPanel.setThrowHandler([this](const inventory::SlotAddress& source, const sf::Vector2f releasedAt) {
            throwItem(source, releasedAt);
        });
        shop.setCatalog(catalog.getShopItems());
        startingLoadout = inventory.saveLoadout();
    }

    void SceneMain::registerSystems() {
        // first, so the chunks are generated, woken and frozen before anything moves
        chunkSystem = &world->registerSystem<systems::ChunkSystem>(game.getScripts(), catalog.getChunkGenerators(),
                                                                   catalog.getStructures(), catalog.getObstacles());
        world->registerSystem<systems::PlayerSystem>();
        world->registerSystem<systems::ProjectileSystem>();
        world->registerSystem<engine::systems::MovementSystem>();
        behaviorSystem = &world->registerSystem<engine::systems::BehaviorSystem>();
        world->registerSystem<engine::systems::SpatialIndexSystem>();
        world->registerSystem<systems::CullingSystem>();
        auto& collisionResponse = world->registerSystem<systems::CollisionResponseSystem>();
        collisionSystem = &world->registerSystem<engine::systems::CollisionSystem>(
            [&collisionResponse](const engine::Event::CollisionDetected& event) {
                return collisionResponse.resolveCollision(event);
            });
        world->registerSystem<systems::HitSystem>();
        world->registerSystem<systems::HitResponseSystem>(game.getEvents());
        world->registerSystem<systems::HealthSystem>();
        world->registerSystem<systems::TurretSystem>(inventory, inventoryPanel);
        world->registerSystem<systems::EnemyWeaponSystem>();
        pickupSystem = &world->registerSystem<systems::PickupSystem>([this](const components::Pickup& pickup) {
            return collectPickup(pickup);
        });
        animationSystem = &world->registerSystem<engine::systems::AnimationSystem>();
        shaderEffectSystem = &world->registerSystem<systems::ShaderEffectSystem>();
        lightingSystem = &world->registerSystem<engine::systems::LightingSystem>();
        world->registerSystem<systems::DrawingSystem>();
    }

    void SceneMain::subscribe() {
        listen<engine::Event::RemoveEntity>([this](const engine::Event::RemoveEntity& e) { world->getECS().destroyEntity(e.entity); });
        listen<engine::Event::EntityDied>([this](const engine::Event::EntityDied& e) { onEntityDied(e); });
        listen<engine::Event::PlayerDied>([this](const engine::Event::PlayerDied&) { enterGameOver(); });
        listen<sf::Event::KeyPressed>([this](const sf::Event::KeyPressed& key) {
            if (key.code == sf::Keyboard::Key::F1) world->debugDraw = !world->debugDraw;
            // final image / scene / glow buffer / bloom / light buffer / normals
            if (key.code == sf::Keyboard::Key::F2) game.getRenderPipeline().cycleDebugView();
            // saves this frame as PNGs (scene, glow buffer, bloom, final) for tuning
            if (key.code == sf::Keyboard::Key::F3) captureRequested = true;
            // pause while playing, resume while paused; nothing during game over
            if (key.code == sf::Keyboard::Key::Escape) setPaused(state == GameState::Playing);
            // picks up the item the prompt names (on the next step)
            if (key.code == sf::Keyboard::Key::E && state == GameState::Playing) pickupSystem->requestInteract();
        });
        // the inventory does its own mouse handling: hover cards, drag and drop, throwing out
        listen<sf::Event::MouseButtonPressed>([this](const sf::Event::MouseButtonPressed& press) {
            if (press.button == sf::Mouse::Button::Left) inventoryPanel.pointerPressed(sf::Vector2f(press.position));
        });
        listen<sf::Event::MouseButtonReleased>([this](const sf::Event::MouseButtonReleased& release) {
            if (release.button == sf::Mouse::Button::Left) inventoryPanel.pointerReleased(sf::Vector2f(release.position));
        });
        listen<sf::Event::MouseMoved>([this](const sf::Event::MouseMoved& move) {
            inventoryPanel.pointerMoved(sf::Vector2f(move.position));
        });
        listen<sf::Event::MouseLeft>([this](const sf::Event::MouseLeft&) { inventoryPanel.pointerLeft(); });
        listen<sf::Event::FocusLost>([this](const sf::Event::FocusLost&) { inventoryPanel.pointerCancelled(); });
    }

    void SceneMain::init() {
        // every run starts from an empty world, whatever the last run left behind
        world->clear();
        game.getRenderPipeline().clearScreenEffects();
        game.startPostEffects();
        simulation.reset();
        state = GameState::Playing;
        pendingAction = ui::RunMenuChoice::None;
        pendingShopAction.reset();
        stats = {};
        newBestScore = false;
        announcedWave = 0;
        spawnRequests.clear();
        scrap = 0;
        shopOpen = false;
        shopWave = 0;
        shopMessage.clear();

        // every run gets its own seed, logged so the run can be played again (L12)
        const std::uint64_t fixedSeed = game.getSettings()->gameplay.seed;
        const std::uint64_t seed = fixedSeed != 0 ? fixedSeed : engine::utility::Random::freshSeed();
        engine::utility::random().reseed(seed);
        engine::logging::info("Run seed {}{}", seed, fixedSeed != 0 ? " (fixed in settings.json)" : "");

        inventory.restoreLoadout(startingLoadout);
        inventoryPanel.setBlocker(std::nullopt);
        bestScore.load();
        subscribe();
        createPlayer();
        // the chunks are seeded from the run seed and counted from where the ship starts
        const auto* start = playerTransform();
        world->getChunks().reset(seed, world->getChunks().getGrid().coordOf(start ? start->getPosition() : sf::Vector2f{}));
        // start centred on the ship so enemies spawn around it and the first frame
        // doesn't swoop in from the old view
        updateCamera(0.f, true);
        startWaves();
    }

    void SceneMain::createPlayer() {
        // handling and health come from the ship file, read every run so they can be
        // tuned without rebuilding
        const auto ship = content::DefinitionLoader{game.getScripts(), game.getAssetManager()}.loadShip(
            engine::utility::dataPath(shipConfigPath), inventory::DefaultTurretMountCount);
        playerEntity = factory.createPlayer(ship, sf::Vector2f(game.getMainWindow().getSize()) / 2.f);
        // how this ship collects things (its "pickups"), read every run like the rest
        pickupSystem->setTuning(ship.pickups);
    }

    void SceneMain::startWaves() {
        if (catalog.getEnemies().empty()) {
            engine::logging::warn("No enemy definitions loaded; the main scene starts without enemies");
            waves.reset({});
            return;
        }
        // the file is read on every run, so wave edits show up on Restart
        spawnFunctions.clear();
        try {
            waves.reset(loadWavePlan(engine::utility::dataPath(waveFilePath)));
            if (waves.empty()) engine::logging::warn("{} has no waves", waveFilePath);
        } catch (const std::exception& error) {
            engine::logging::error("{}; using a single endless wave instead", error.what());
            waves.reset(fallbackWavePlan(catalog.getEnemies().front().id));
        }
    }

    void SceneMain::destroy() {
        connections.clear();
        world->clear();
        // the run's entities are all gone, and so are their ecs:state tables
        game.getScripts().forgetEntityState([](engine::ecs::Entity) { return false; });
        playerEntity.reset();
        spawnRequests.clear();
        pendingAction = ui::RunMenuChoice::None;
        pendingShopAction.reset();
        shopOpen = false;
        inventoryPanel.setBlocker(std::nullopt);
        // other scenes draw with the plain window view
        // (sized to the current window, so menus aren't stretched after a resize)
        auto& window = game.getMainWindow();
        window.setView(engine::utility::pixelView(sf::Vector2f(window.getSize())));
    }

    components::Health* SceneMain::playerHealth() const {
        return playerEntity ? world->getECS().tryGetComponent<components::Health>(*playerEntity) : nullptr;
    }

    const engine::components::Transform* SceneMain::playerTransform() const {
        return playerEntity ? world->getECS().tryGetComponent<engine::components::Transform>(*playerEntity) : nullptr;
    }

    ui::HullReading SceneMain::playerHull() const {
        const auto* health = playerHealth();
        if (!health) return {};
        return {.current = health->current, .max = health->max, .dead = health->dead, .present = true};
    }

    void SceneMain::updateCamera(const float elapsedTime, const bool snap) {
        auto& camera = world->getCamera();
        // one world unit per pixel, so resizing shows more of the world instead of stretching it
        camera.setSize(sf::Vector2f(game.getMainWindow().getSize()));

        const auto* ship = playerTransform();
        if (!ship) return; // no ship: the camera stays where it last was

        // fraction of the remaining distance closed per second; higher = tighter follow
        constexpr float followRate = 8.f;
        const float blend = snap ? 1.f : std::min(1.f, followRate * elapsedTime);
        camera.setCenter(camera.getCenter() + (ship->getPosition() - camera.getCenter()) * blend);
    }

    void SceneMain::update(const float elapsedTime) {
        runPendingAction();
        // "Main menu" switched scenes: this scene is torn down, draw nothing more
        if (game.getSceneManager().getCurrentScene() != this) return;
        runShopAction();
        frameTime.add(elapsedTime);

        if (state == GameState::Playing) {
            simulation.run(elapsedTime, [this](const float deltaTime) {
                step(deltaTime);
                // the ship died (or Escape was pressed) during this step: stop here
                return state == GameState::Playing;
            });
        } else if (state == GameState::GameOver) {
            // the world is frozen, but explosions, flashes and shader effects still play
            // out and clean up after themselves
            simulation.run(elapsedTime, [this](const float deltaTime) {
                animationSystem->update(deltaTime);
                shaderEffectSystem->update(deltaTime);
                lightingSystem->update(deltaTime);
                dispatchWorldEvents();
            });
        }

        // paused and game over keep drawing the frozen world, so the wreck stays on screen
        drawWorld(elapsedTime);
        dispatchWorldEvents();
    }

    void SceneMain::drawWorld(const float elapsedTime) {
        updateCamera(elapsedTime, false);
        game.getRenderPipeline().update(elapsedTime);
        auto& window = game.getMainWindow();
        auto& pipeline = game.getRenderPipeline();

        // the world goes into the pipeline's targets and comes out post-processed;
        // the indicators (and later the UI) are drawn onto the window over it
        // Lua's effects.every_frame functions, e.g. to drive a shader from the ship's health
        systems::runFrameHooks(game, elapsedTime);
        if (pipeline.begin(window.getSize(), world->getCamera())) {
            starfield.draw(pipeline.scene(), world->getCamera());
            world->getECS().render();
            pipeline.present(window);
            if (captureRequested) {
                captureRequested = false;
                captureFrame(window, pipeline, game.getSaveDirs().screenshots);
            }
        }
        window.setView(world->getCamera());
        drawEnemyIndicators();
    }

    void SceneMain::drawEnemyIndicators() {
        indicatorPositions.clear();
        // not the frozen ones out in loaded chunks
        world->getECS().view<components::Enemy, engine::components::Transform>(engine::ecs::exclude<engine::components::Dormant>).each(
            [this](const engine::ecs::Entity, const components::Enemy&, const engine::components::Transform& transform) {
                indicatorPositions.push_back(transform.getPosition());
            });
        graphics::drawOffscreenIndicators(game.getMainWindow(), world->getCamera(), indicatorPositions);
    }

    void SceneMain::step(const float deltaTime) {
        stepTime.add(engine::utility::measureSeconds([&] { world->getECS().update(deltaTime); }));
        behaviorTime.add(behaviorSystem->lastUpdateSeconds);
        chunkTime.add(chunkSystem->lastUpdateSeconds);
        collisionTime.add(collisionSystem->lastUpdateSeconds);
        // hits, deaths and removals from this step are handled before the next
        // step, so a destroyed projectile can't hit again in the same frame
        dispatchWorldEvents();
        // ecs:state tables of whatever was removed this step, however it was removed
        auto& entities = world->getECS();
        game.getScripts().forgetEntityState(
            [&entities](const engine::ecs::Entity entity) { return entities.isEntityAlive(entity); });
        if (state != GameState::Playing) return;

        stats.timeSurvived += deltaTime;
        // a cleared wave opens the shop; the next wave waits until it is closed
        if (!shopOpen && !shop.empty() && waves.betweenWaves() && waves.waveNumber() > shopWave) openShop();
        // a chunk's own enemies (sentries waiting out in space) don't hold the next wave back
        auto& ecs = world->getECS();
        const auto waveEnemies = ecs.count<components::Enemy>() - ecs.count<components::Enemy, engine::components::ChunkMember>();
        if (!shopOpen) waves.update(deltaTime, waveEnemies, spawnRequests);
        if (waves.waveNumber() != announcedWave) {
            announcedWave = waves.waveNumber();
            // its sound and look are in actions.json
            systems::triggerAction(*world, "wave_start", engine::ecs::NullEntity);
            world->getEventDispatcher().push(engine::Event::WaveStarted{.wave = announcedWave});
        }
        spawnWaveEnemies();
    }

    void SceneMain::spawnWaveEnemies() {
        const auto* ship = playerTransform();
        const auto facing = ship ? std::optional(ship->getPosition()) : std::nullopt;
        for (const auto& request : spawnRequests) {
            const auto* definition = catalog.findEnemy(request.enemy);
            if (!definition) break;
            try {
                // a Lua spawn function's place, or the entry's pattern (E6)
                std::optional<sf::Vector2f> position;
                if (!request.spawnFunction.empty()) position = luaSpawnPosition(request);
                if (!position) position = spawnPosition(request, world->getCamera(), engine::utility::random());
                factory.createEnemy(*definition, *position, request.healthScale, facing);
            } catch (const std::exception& error) {
                engine::logging::writeOnce<engine::logging::Level::Error>("spawn " + definition->id, "Failed to spawn enemy '{}': {}",
                                                          definition->id, error.what());
            }
        }
        spawnRequests.clear();
    }

    std::optional<sf::Vector2f> SceneMain::luaSpawnPosition(const SpawnRequest& request) {
        const auto& name = request.spawnFunction;
        const std::string what = "wave spawn function '" + name + "'";
        auto& function = spawnFunctions[name];
        if (function.empty()) {
            try {
                function = game.getScripts().function(waves.script(), name);
            } catch (const std::exception& error) {
                engine::logging::writeOnce<engine::logging::Level::Error>(what + " load", "{}: {}", what, error.what());
                return std::nullopt;
            }
        }
        if (!function.defined()) {
            if (!function.isDisabled()) {
                engine::logging::writeOnce<engine::logging::Level::Warn>(what + " missing", "{} isn't defined in {}; using ring spawns",
                                                         what, waves.script());
            }
            return std::nullopt;
        }
        // what the function gets: the entry's spawn and the view (see CUSTOM_ENTITIES.md, Waves)
        auto& lua = game.getScripts().state();
        const auto& camera = world->getCamera();
        sol::table context = lua.create_table();
        context["world"] = world.get();
        context["enemy"] = request.enemy;
        context["index"] = request.index + 1;
        context["count"] = request.groupSize;
        context["side"] = request.side;
        context["center"] = camera.getCenter();
        context["view_size"] = camera.getSize();
        if (const auto* ship = playerTransform()) context["ship"] = ship->getPosition();
        const auto result = function.call(what, context);
        if (!result) return std::nullopt;
        if (result->get_type() == sol::type::userdata && result->get<sol::object>().is<sf::Vector2f>()) {
            return result->get<sf::Vector2f>();
        }
        engine::logging::writeOnce<engine::logging::Level::Warn>(what + " answer", "{} must return an sf.Vector2f; using ring spawns",
                                                 what);
        return std::nullopt;
    }

    void SceneMain::onEntityDied(const engine::Event::EntityDied& event) {
        // the entity is removed by a RemoveEntity queued after this event,
        // so its components can still be read here
        auto& ecs = world->getECS();
        if (!ecs.isEntityAlive(event.entity)) return;
        // copy what's needed first: spawning drops and effects adds components
        const auto position = systems::positionOf(ecs, event.entity);
        if (const auto* enemy = ecs.tryGetComponent<components::Enemy>(event.entity)) {
            // its Lua on_death first, while everything about it can still be read
            components::runEnemyHook(*enemy, &components::EnemyHooks::onDeath,
                                     {.world = *world, .entity = event.entity, .killer = event.killer});
        }
        // looked up again: the hook may have changed the enemy's components
        if (const auto* enemy = ecs.tryGetComponent<components::Enemy>(event.entity)) {
            onEnemyKilled(event.entity, catalog.findEnemy(enemy->definitionId), position);
        }
        if (ecs.hasComponent<engine::components::Obstacle>(event.entity)) onObstacleDestroyed(event.entity, position);
        // the entity is still there, so its own "death" effects (explosion, sound) can find it
        systems::triggerAction(*world, "death", event.entity, position, {.source = event.killer});
    }

    void SceneMain::onEnemyKilled(const engine::ecs::Entity enemy, const content::EnemyDefinition* definition,
                                  const std::optional<sf::Vector2f> position) {
        if (state == GameState::GameOver) return;
        stats.score += world->getECS().getComponent<components::Enemy>(enemy).scoreValue;
        ++stats.kills;
        if (!definition || !position) return;
        if (definition->scrap > 0) factory.spawnScrap(definition->scrap, *position);

        auto& random = engine::utility::random();
        if (definition->loot.empty() || definition->dropChance <= 0.f || !random.chance(definition->dropChance)) return;
        factory.spawnSpellPickup(definition->loot[random.integer<std::size_t>(0, definition->loot.size() - 1)],
                                 *position);
    }

    void SceneMain::onObstacleDestroyed(const engine::ecs::Entity obstacle, const std::optional<sf::Vector2f> position) {
        auto& ecs = world->getECS();
        // copied: spawning adds components, which may move this one
        const auto rock = ecs.getComponent<engine::components::Obstacle>(obstacle);
        const auto* definition = catalog.findObstacle(rock.definitionId);
        if (!definition || !position) return;
        const auto* body = ecs.tryGetComponent<engine::components::Rigidbody>(obstacle);
        const sf::Vector2f drift = body ? body->velocity : sf::Vector2f{};
        // as much scrap as there was rock
        const int value = static_cast<int>(std::lround(static_cast<float>(definition->scrap) * rock.scale * rock.scale));
        if (value > 0) factory.spawnScrap(value, *position);

        const float pieceScale = rock.scale * definition->splitScale;
        const auto* piece = definition->splitInto.empty() ? nullptr : catalog.findObstacle(definition->splitInto);
        if (!piece || definition->splitCount <= 0 || pieceScale < definition->splitMinScale) return;
        auto& random = engine::utility::random();
        const float turn = random.uniform(0.f, 360.f);
        for (int i = 0; i < definition->splitCount; ++i) {
            // spread evenly around, flying apart from where the rock was
            const auto direction = sf::Vector2f(1.f, sf::degrees(turn + 360.f * static_cast<float>(i) /
                                                                     static_cast<float>(definition->splitCount)));
            const float offset = piece->radius * pieceScale * 0.6f;
            const auto made = factory.createObstacle(
                *piece, *position + direction * offset,
                {.scale = pieceScale, .rotation = random.uniform(0.f, 360.f),
                 .velocity = drift + direction * random.uniform(40.f, 110.f), .spin = random.uniform(-60.f, 60.f)});
            // kept by the chunk it is in, like the rock was, so it is saved with it
            (void)world->getChunks().takeIn(ecs, made);
        }
    }

    bool SceneMain::collectPickup(const components::Pickup& pickup) {
        if (pickup.scrap > 0) {
            scrap += pickup.scrap;
            systems::triggerAction(*world, "pickup_scrap", playerEntity.value_or(engine::ecs::NullEntity));
            return true;
        }
        // an item: it goes back into the inventory just as it was thrown out
        std::string name;
        if (pickup.spell) {
            name = pickup.spell->getName();
            if (!inventory.storeSpell(*pickup.spell)) {
                inventoryPanel.showMessage("No free spell slot for " + name + ". Throw something out to make room.");
                return false;
            }
        } else if (pickup.turret) {
            name = pickup.turret->getName();
            if (!inventory.storeTurret(*pickup.turret)) {
                inventoryPanel.showMessage("No free turret mount for " + name + ". Throw one out to make room.");
                return false;
            }
        } else {
            return false;
        }
        inventoryPanel.showMessage("Picked up " + name + ".");
        systems::triggerAction(*world, "pickup", playerEntity.value_or(engine::ecs::NullEntity));
        engine::logging::info("Picked up {}", name);
        return true;
    }

    void SceneMain::throwItem(const inventory::SlotAddress& source, const sf::Vector2f releasedAt) {
        if (state != GameState::Playing) return;
        const auto* ship = playerTransform();
        if (!ship || playerHull().dead) return;
        // copied now: spawning the pickup may move the component pools
        const auto shipPosition = ship->getPosition();
        const auto aim = game.getMainWindow().mapPixelToCoords(sf::Vector2i(releasedAt), world->getCamera());
        auto direction = aim - shipPosition;
        direction = direction.lengthSquared() > 1.f ? direction.normalized() : sf::Vector2f{0.f, -1.f};
        // it leaves from just outside the hull and glides towards the mouse
        constexpr float throwOffset = 28.f;
        const auto start = shipPosition + direction * throwOffset;
        const auto velocity = direction * pickupSystem->getTuning().throwSpeed;

        std::string name;
        engine::ecs::Entity thrown = engine::ecs::NullEntity;
        if (source.holdsSpell()) {
            auto spell = inventory.takeSpell(source);
            if (!spell) return;
            name = spell->getName();
            thrown = factory.spawnItem(std::move(*spell), start, velocity);
        } else {
            auto turret = inventory.takeTurret(source.index);
            if (!turret) return;
            name = turret->getName();
            thrown = factory.spawnItem(std::move(*turret), start, velocity);
        }
        inventoryPanel.showMessage("Threw out " + name + ". Fly close and press E to pick it up again.");
        systems::triggerAction(*world, "throw_item", thrown);
    }

    void SceneMain::drawPickupPrompt(nk_context* ctx, const sf::Vector2u window) const {
        if (state != GameState::Playing || engine::ui::Console::isOpen()) return;
        const auto entity = pickupSystem->getInteractable();
        auto& ecs = world->getECS();
        if (!entity || !ecs.isEntityAlive(*entity)) return;
        const auto* pickup = ecs.tryGetComponent<components::Pickup>(*entity);
        const auto* transform = ecs.tryGetComponent<engine::components::Transform>(*entity);
        if (!pickup || pickup->taken || !transform) return;

        const auto center = sf::Vector2f(game.getMainWindow().mapCoordsToPixel(transform->getPosition(),
                                                                                 world->getCamera()));
        const bool room = pickup->spell    ? inventory.hasFreeSpellSlot()
                        : pickup->turret   ? inventory.hasFreeTurretMount()
                                           : true;
        const std::string label = pickup->label.empty() ? "it" : pickup->label;
        // above the item; red when it wouldn't fit
        constexpr float itemHalfSize = 18.f;
        ui::drawPrompt(ctx, "PickupPrompt", window, center - sf::Vector2f{0.f, itemHalfSize + 4.f},
                       room ? "Press E to pick up " + label : "No room for " + label + " - throw something out",
                       room ? nk_rgb(255, 230, 140) : nk_rgb(240, 110, 100));

        // and its card beside it, as when hovering it in the inventory
        const sf::FloatRect anchor{center - sf::Vector2f{itemHalfSize, itemHalfSize}, {2.f * itemHalfSize, 2.f * itemHalfSize}};
        const ui::ItemCardOptions options{.windowName = "PickupCard"};
        if (pickup->spell) {
            ui::drawItemCard(ctx, window, anchor,
                             {.info = inventory::describe(*pickup->spell), .icon = pickup->spell->getIcon()}, options);
        } else if (pickup->turret) {
            ui::drawItemCard(ctx, window, anchor,
                             {.info = inventory::describe(*pickup->turret), .icon = pickup->turret->getIcon(),
                              .turret = pickup->turret.get()},
                             options);
        }
    }

    void SceneMain::enterGameOver() {
        if (state == GameState::GameOver) return;
        state = GameState::GameOver;
        simulation.reset();
        engine::logging::info("Player ship destroyed: score {}, {} kills, survived {}, wave {}", stats.score, stats.kills,
                      ui::formatTime(stats.timeSurvived), waves.waveNumber());
        newBestScore = bestScore.submit(stats.score);
    }

    void SceneMain::setPaused(const bool paused) {
        if (paused && state == GameState::Playing) {
            state = GameState::Paused;
        } else if (!paused && state == GameState::Paused) {
            state = GameState::Playing;
            // don't make up for the paused time with a burst of steps
            simulation.reset();
        }
    }

    void SceneMain::openShop() {
        shopOpen = true;
        shopWave = waves.waveNumber();
        shop.open(engine::utility::random().engine());
        shopMessage.clear();
        systems::triggerAction(*world, "shop_open", engine::ecs::NullEntity);
        engine::logging::info("Wave {} cleared; shop open with {} scrap", shopWave, scrap);
    }

    void SceneMain::runShopAction() {
        if (!pendingShopAction) return;
        const auto action = *std::exchange(pendingShopAction, std::nullopt);
        if (!shopOpen || state != GameState::Playing) return;

        using Kind = ui::ShopChoice::Kind;
        switch (action.kind) {
            case Kind::Buy: {
                if (!shop.canBuy(action.offer, scrap)) return;
                const auto& item = shop.getOffers()[action.offer].item;
                bool delivered = false;
                if (item.kind == ShopItemKind::Spell) {
                    if (const auto* spell = catalog.findSpell(item.id)) delivered = inventory.storeSpell(*spell).has_value();
                } else if (const auto* turret = catalog.findTurret(item.id)) {
                    // comes with its usual spells loaded
                    delivered = inventory.storeTurret(*turret).has_value();
                }
                if (!delivered) {
                    shopMessage = "No room for " + item.name;
                    return;
                }
                shopMessage = "Bought " + item.name;
                engine::logging::info("Bought {} for {} scrap", item.name, item.price);
                shop.buy(action.offer, scrap);
                systems::triggerAction(*world, "shop_buy", engine::ecs::NullEntity);
                break;
            }
            case Kind::Repair: {
                auto* health = playerHealth();
                if (!health || scrap < Shop::RepairPrice || health->dead || health->current >= health->max) return;
                health->heal(health->max * Shop::RepairFraction);
                scrap -= Shop::RepairPrice;
                shopMessage = "Hull repaired";
                // on the ship, so a repair can glow on it
                systems::triggerAction(*world, "shop_repair", playerEntity.value_or(engine::ecs::NullEntity));
                break;
            }
            case Kind::Reroll:
                if (shop.reroll(scrap, engine::utility::random().engine())) shopMessage.clear();
                break;
            case Kind::Close:
                shopOpen = false;
                inventoryPanel.setBlocker(std::nullopt);
                break;
        }
    }

    void SceneMain::runPendingAction() {
        switch (std::exchange(pendingAction, ui::RunMenuChoice::None)) {
            case ui::RunMenuChoice::None:
                break;
            case ui::RunMenuChoice::Resume:
                setPaused(false);
                break;
            case ui::RunMenuChoice::Restart:
                destroy();
                init();
                break;
            case ui::RunMenuChoice::MainMenu:
                game.getSceneManager().changeScene("main_menu");
                break;
        }
    }

    ui::DebugView SceneMain::debugView() const {
        auto& ecs = world->getECS();
        return {
            .frame = frameTime.get(),
            .step = stepTime.get(),
            .behavior = behaviorTime.get(),
            .collision = collisionTime.get(),
            .chunks = chunkTime.get(),
            .trianglePairs = collisionSystem->lastTrianglePairs,
            .gpu = collisionSystem->lastUsedGpu,
            // stored ones are alive too, but with nothing on them; they are counted apart
            .entities = ecs.getAliveCount() - std::min(ecs.getAliveCount(), world->getChunks().storedEntityCount()),
            .enemies = ecs.count<components::Enemy>(),
            .projectiles = ecs.count<components::Projectile>(),
            .quadtreeNodes = world->getSpatialIndex().nodeCount(),
            .activeChunks = world->getChunks().count(engine::systems::ChunkState::Active),
            .loadedChunks = world->getChunks().count(engine::systems::ChunkState::Loaded),
            .queuedChunks = world->getChunks().count(engine::systems::ChunkState::Queued),
            .savedChunks = world->getChunks().savedCount(),
            .storedEntities = world->getChunks().storedEntityCount(),
            .storedRecipes = world->getChunks().recipeCount(),
            .storedBytes = world->getChunks().storedByteCount(),
            .chunkGroups = world->getChunks().groupCount(),
            .sectors = world->getSectors().sectorCount(),
            .structures = world->getSectors().structureCount(),
            .chunkSize = world->getSpatialIndex().grid().size(),
            .errors = engine::logging::errorCount(),
        };
    }

    std::vector<ui::ChunkLabel> SceneMain::chunkLabels() const {
        std::vector<ui::ChunkLabel> labels;
        const auto& index = world->getSpatialIndex();
        const auto& chunks = world->getChunks();
        const auto& camera = world->getCamera();
        const auto visible = engine::utility::visibleArea(camera);
        const auto& window = game.getMainWindow();
        index.forEachChunk([&](const engine::systems::ChunkCoord coord, const engine::systems::Quadtree& tree) {
            const auto shown = index.grid().boundsOf(coord).findIntersection(visible);
            if (!shown) return;
            const auto corner = sf::Vector2f(window.mapCoordsToPixel(shown->position, camera));
            std::string text = std::format("({}, {})", coord.x, coord.y);
            if (const auto* chunk = chunks.find(coord)) {
                text += std::format(" {} {}", engine::systems::nameOf(chunk->state),
                                    chunk->generator.empty() ? std::string("(none)") : chunk->generator);
                if (const auto kept = chunks.memberCount(world->getECS(), coord, *chunk)) text += std::format(", keeps {}", kept);
                if (world->getSectors().structureAt(coord)) {
                    text += ", structure";
                } else if (chunks.groupOf(coord)) {
                    text += ", grouped";
                }
            }
            text += std::format(", {} indexed", tree.queryAll().size());
            labels.push_back({.position = corner + sf::Vector2f(4.f, 4.f), .text = std::move(text)});
        });
        return labels;
    }

    ui::ChunkMapView SceneMain::chunkMapView() const {
        const auto& chunks = world->getChunks();
        // the unload ring and one more, so the unloaded edge shows
        const auto range = chunks.keepRange().grown(1);
        if (range.empty()) return {};
        ui::ChunkMapView view{.columns = range.width(), .rows = range.height()};
        view.cells.reserve(range.count());
        range.forEach([&](const engine::systems::ChunkCoord coord) {
            if (const auto state = chunks.stateOf(coord)) {
                switch (*state) {
                    case engine::systems::ChunkState::Active: view.cells.push_back(ui::ChunkCell::Active); return;
                    case engine::systems::ChunkState::Loaded: view.cells.push_back(ui::ChunkCell::Loaded); return;
                    case engine::systems::ChunkState::Queued: view.cells.push_back(ui::ChunkCell::Queued); return;
                }
            }
            view.cells.push_back(chunks.isSaved(coord) ? ui::ChunkCell::Saved : ui::ChunkCell::Unloaded);
        });
        const auto& shown = chunks.viewRange();
        view.view = {{shown.min.x - range.min.x, shown.min.y - range.min.y}, {shown.width(), shown.height()}};
        chunks.forEachGroup([&](const engine::systems::ChunkRange& group) {
            const auto shownPart = group.overlap(range);
            if (shownPart.empty()) return;
            view.groups.push_back({{shownPart.min.x - range.min.x, shownPart.min.y - range.min.y},
                                   {shownPart.width(), shownPart.height()}});
        });
        if (range.contains(chunks.getOrigin())) {
            view.origin = sf::Vector2i{chunks.getOrigin().x - range.min.x, chunks.getOrigin().y - range.min.y};
        }
        return view;
    }

    void SceneMain::drawUI(nk_context* ctx) {
        // the inventory takes the mouse only while playing (and not while typing in the console)
        inventoryPanel.setEnabled(state == GameState::Playing && !engine::ui::Console::isOpen());
        inventoryPanel.update();
        SceneBase::drawUI(ctx); // the inventory
        const auto window = game.getMainWindow().getSize();
        const auto hull = playerHull();

        hud.drawStatus(ctx, window, {.hull = hull, .stats = stats, .waves = waves, .bestScore = bestScore.get(),
                                     .scrap = scrap, .shopOpen = shopOpen});
        if (world->debugDraw) {
            hud.drawChunkLabels(ctx, window, chunkLabels());
            hud.drawDebug(ctx, window, debugView());
            hud.drawChunkMap(ctx, window, chunkMapView());
        }
        // "Press E to pick up ..." over the item the ship is next to (under the shop)
        drawPickupPrompt(ctx, window);

        if (shopOpen && state == GameState::Playing) {
            inventoryPanel.setBlocker(ui::GameHud::shopBounds(window));
            if (auto choice = hud.drawShop(ctx, window,
                                           {.shop = shop, .wave = shopWave, .scrap = scrap, .hull = hull,
                                            .spellRoom = inventory.hasFreeSpellSlot(),
                                            .mountRoom = inventory.hasFreeTurretMount(), .message = shopMessage})) {
                pendingShopAction = choice;
            }
        } else {
            inventoryPanel.setBlocker(std::nullopt);
        }
        // the hovered item's card, or the item being dragged, in front of the panels above
        inventoryPanel.drawOverlay(ctx, window);

        if (state != GameState::Playing) {
            const auto choice = hud.drawRunMenu(ctx, window, {.gameOver = state == GameState::GameOver, .stats = stats,
                                                              .wave = waves.waveNumber(), .bestScore = bestScore.get(),
                                                              .newBestScore = newBestScore});
            if (choice != ui::RunMenuChoice::None) pendingAction = choice;
        }
    }

    void SceneMain::dispatchWorldEvents() {
        world->getEventDispatcher().drainInto(game.getEvents());
    }
}
