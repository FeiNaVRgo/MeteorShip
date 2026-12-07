#include "game/SceneLogic/Scenes/SceneMain.h"

#include <algorithm>
#include <cstdint>
#include <exception>
#include <memory>
#include <utility>

#include "engine/Components/ChunkMember.h"
#include "engine/Components/Transform.h"
#include "engine/Graphics/FrameCapture.h"
#include "engine/Systems/Behavior/BehaviorSystem.h"
#include "engine/Systems/Drawing/AnimationSystem.h"
#include "engine/Systems/Drawing/LightingSystem.h"
#include "engine/Systems/Physics/CollisionSystem.h"
#include "engine/Systems/Physics/MovementSystem.h"
#include "engine/Systems/Spatial/SpatialIndexSystem.h"
#include "engine/UI/Console.h"
#include "engine/Utility/DataPath.h"
#include "engine/Utility/Log.h"
#include "engine/Utility/Math.h"
#include "engine/Utility/Random.h"
#include "engine/Utility/Reflection.h"
#include "engine/nuklear_config.h"
#include "game/Components/Abilities.h"
#include "game/Components/Enemy.h"
#include "game/Components/Health.h"
#include "game/Components/PilotStats.h"
#include "game/Components/Pickup.h"
#include "game/Content/DefinitionLoader.h"
#include "game/Game.h"
#include "game/Scripting/Bodies.h"
#include "game/Scripting/Pilots.h"
#include "game/Graphics/OffscreenIndicators.h"
#include "game/Systems/Drawing/Actions.h"
#include "game/Systems/Drawing/DrawingSystem.h"
#include "game/Systems/Drawing/ShaderEffectSystem.h"
#include "game/Systems/Enemy/EnemyWeaponSystem.h"
#include "game/Systems/Health/HealthSystem.h"
#include "game/Systems/Physics/CollisionResponse.h"
#include "game/Systems/Physics/GravitySystem.h"
#include "game/Systems/Physics/HitResponseSystem.h"
#include "game/Systems/Physics/HitSystem.h"
#include "game/Systems/Pickup/PickupSystem.h"
#include "game/Systems/Player/AbilitySystem.h"
#include "game/Systems/Player/PlayerSystem.h"
#include "game/Systems/Player/TurretSystem.h"
#include "game/Systems/Projectiles/ProjectileSystem.h"
#include "game/Systems/Queries.h"
#include "game/Systems/Spatial/ChunkSystem.h"
#include "game/Systems/Spatial/CullingSystem.h"
#include "game/UI/ItemCard.h"

namespace ms::scene_logic::scenes {
    namespace {
        // assets/ships/<id>.json
        std::filesystem::path shipPath(const std::string_view id) {
            return engine::utility::dataPath("assets/ships/" + std::string(id) + ".json");
        }
    }

    template<typename E, typename Handler>
    void SceneMain::listen(Handler&& handler) {
        connections.emplace_back(game.getEvents().subscribe<E>(std::forward<Handler>(handler)));
    }

    SceneMain::SceneMain(Game& game, std::string name)
        : SceneBase(game, std::move(name)),
          catalog(Catalog::load(content::DefinitionLoader{game.getScripts(), game.getAssetManager()})),
          factory(game, world, catalog),
          bestScore(game.getSaveDirs().saves),
          waves(game, *world, catalog, factory),
          hud(menuButtonSkin()) {
        registerSystems();
        installSpawners();
        ui.root = std::make_unique<engine::ui::UINode>();
        inventoryPanel.build(*ui.root);
        // an item dragged out of the inventory is thrown into space towards the mouse
        inventoryPanel.setThrowHandler([this](const inventory::SlotAddress& source, const sf::Vector2f releasedAt) {
            throwItem(source, releasedAt);
        });
        shop.setCatalog(catalog.getShopItems());
        emptyLoadout = inventory.saveLoadout();
    }

    void SceneMain::registerSystems() {
        // first, so the chunks are generated, woken and frozen before anything moves
        world->registerSystem<systems::ChunkSystem>(game.getScripts(), catalog.getChunkGenerators(),
                                                    catalog.getStructures());
        world->registerSystem<systems::PlayerSystem>();
        // the pilot's abilities, right after its flying (a dash adds to this step's speed)
        world->registerSystem<systems::AbilitySystem>();
        world->registerSystem<systems::ProjectileSystem>();
        // after the ship and the shots have steered, so the pull comes on top
        world->registerSystem<systems::GravitySystem>();
        world->registerSystem<engine::systems::MovementSystem>();
        world->registerSystem<engine::systems::BehaviorSystem>();
        world->registerSystem<engine::systems::SpatialIndexSystem>();
        world->registerSystem<systems::CullingSystem>();
        world->registerSystem<engine::systems::CollisionSystem>(
            [&world = *world](const engine::Event::CollisionDetected& event) { return systems::resolveCollision(world, event); });
        world->registerSystem<systems::HitSystem>();
        world->registerSystem<systems::HitResponseSystem>(game.getEvents());
        world->registerSystem<systems::HealthSystem>();
        world->registerSystem<systems::TurretSystem>(inventory, inventoryPanel);
        world->registerSystem<systems::EnemyWeaponSystem>();
        world->registerSystem<systems::PickupSystem>([this](const components::Pickup& pickup) { return collectPickup(pickup); });
        // presentation: these keep going after game over (see update)
        world->registerSystem<engine::systems::AnimationSystem>();
        world->registerSystem<systems::ShaderEffectSystem>();
        world->registerSystem<engine::systems::LightingSystem>();
        world->registerSystem<systems::DrawingSystem>();
    }

    void SceneMain::installSpawners() {
        // summoners, enemies that split on death...: full health, facing the ship.
        // Logged, and NullEntity, when there are no enemies at all or it fails.
        world->setEnemySpawner([this](const std::string& id, const sf::Vector2f position) -> engine::ecs::Entity {
            const auto* definition = catalog.findEnemy(id);
            if (!definition) {
                engine::logging::writeOnce<engine::logging::Level::Warn>("spawn_enemy " + id, "spawn_enemy: no enemy '{}'", id);
                return engine::ecs::NullEntity;
            }
            try {
                return factory.createEnemy(*definition, position, 1.f, playerPosition());
            } catch (const std::exception& error) {
                engine::logging::writeOnce<engine::logging::Level::Error>(
                    "spawn_enemy failed " + id, "spawn_enemy '{}' failed: {}", id, error.what());
                return engine::ecs::NullEntity;
            }
        });
        // body kinds defined in Lua: chunk generators, structures, world:spawn_body
        world->setBodySpawner([this](const std::string& kind, const sf::Vector2f position,
                                     const engine::components::Placement& placement) -> engine::ecs::Entity {
            return scripting::spawnBody(*world, game.getScripts(), kind, position, placement);
        });
        // chunk generators' caches, scripted rewards
        world->setScrapSpawner([this](const int value, const sf::Vector2f position, const float life) {
            return factory.spawnScrap(value, position, life);
        });
    }

    void SceneMain::subscribe() {
        listen<engine::Event::RemoveEntity>([this](const engine::Event::RemoveEntity& e) { world->getECS().destroyEntity(e.entity); });
        listen<engine::Event::EntityDied>([this](const engine::Event::EntityDied& e) { onEntityDied(e); });
        listen<engine::Event::PlayerDied>([this](const engine::Event::PlayerDied&) { enterGameOver(); });
        listen<engine::Event::WaveStarted>([this](const engine::Event::WaveStarted& e) {
            runPilotHook(engine::ecs::NullEntity, e.wave, false);
        });
        listen<sf::Event::KeyPressed>([this](const sf::Event::KeyPressed& key) {
            using Key = sf::Keyboard::Key;
            switch (key.code) {
                case Key::F1:
                    world->debugDraw = !world->debugDraw;
                    break;
                case Key::F2: // final image / scene / glow buffer / bloom / light buffer / normals
                    game.getRenderPipeline().cycleDebugView();
                    break;
                case Key::F3: // saves this frame's render buffers as PNGs, for tuning
                    captureRequested = true;
                    break;
                case Key::Escape: // pause while playing, resume while paused; nothing during game over
                    setPaused(state == State::Playing);
                    break;
                case Key::E: // picks up the item the prompt names (on the next step)
                    if (auto* reach = playerReach(); reach && state == State::Playing) reach->interactRequested = true;
                    break;
                default:
                    break;
            }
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
        state = State::Playing;
        stats = {};
        newBestScore = false;
        scrap = 0;
        scrapFraction = 0.f;
        shopOpen = false;
        shopWave = 0;
        shopMessage.clear();
        pendingAction = ui::RunMenuChoice::None;
        pendingShopAction.reset();

        // every run gets its own seed, logged so the run can be played again (L12)
        const std::uint64_t fixedSeed = game.getSettings()->gameplay.seed;
        const std::uint64_t seed = fixedSeed != 0 ? fixedSeed : engine::utility::Random::freshSeed();
        engine::utility::random().reseed(seed);
        engine::logging::info("Run seed {}{}", seed, fixedSeed != 0 ? " (fixed in settings.json)" : "");

        pilotId = choosePilot();
        equipPilot();
        inventoryPanel.setBlocker(std::nullopt);
        bestScore.load();
        subscribe();
        createPlayer();
        // the chunks are seeded from the run seed and counted from where the ship starts
        auto& chunks = world->getChunks();
        chunks.reset(seed, chunks.getGrid().coordOf(playerPosition().value_or(sf::Vector2f{})));
        // start centred on the ship so enemies spawn around it and the first frame
        // doesn't swoop in from the old view
        updateCamera(0.f, true);
        waves.start();
    }

    std::string SceneMain::choosePilot() const {
        const sol::state_view lua(game.getScripts().state());
        const auto& wanted = game.getRunSetup().pilot;
        if (!wanted.empty() && scripting::pilotTable(lua, wanted)) return wanted;
        const auto pilots = scripting::listPilots(lua);
        if (pilots.empty()) {
            engine::logging::writeOnce<engine::logging::Level::Warn>(
                "no pilots", "No pilots are defined (scripts/lua/pilots); the ship flies without one");
            return {};
        }
        if (!wanted.empty()) engine::logging::warn("No pilot '{}'; {} flies instead", wanted, pilots.front().id);
        return pilots.front().id;
    }

    void SceneMain::equipPilot() {
        inventory.restoreLoadout(emptyLoadout);
        const auto pilot = scripting::readPilot(game.getScripts().state(), pilotId);
        catalog.equip(inventory, pilot && pilot->turrets ? *pilot->turrets : catalog.getStartingTurrets(),
                      pilot && pilot->spells ? *pilot->spells : catalog.getStartingSpells());
    }

    void SceneMain::createPlayer() {
        // handling and health come from the ship file, read every run so they can be
        // tuned without rebuilding; then the pilot's stats change them
        const content::DefinitionLoader loader{game.getScripts(), game.getAssetManager()};
        const auto pilot = scripting::readPilot(game.getScripts().state(), pilotId);
        const std::string shipId = pilot ? pilot->ship : std::string(scripting::DefaultShip);
        content::ShipDefinition ship;
        try {
            ship = loader.loadShip(shipPath(shipId), inventory::DefaultTurretMountCount);
        } catch (const std::exception& error) {
            if (shipId == scripting::DefaultShip) throw; // no ship at all: nothing to fly
            engine::logging::error("{}; {} flies the {} instead", error.what(), pilot->name, scripting::DefaultShip);
            ship = loader.loadShip(shipPath(scripting::DefaultShip), inventory::DefaultTurretMountCount);
        }
        if (pilot) scripting::applyPilotStats(ship, pilot->shipStats);
        player = factory.createPlayer(ship, sf::Vector2f(game.getMainWindow().getSize()) / 2.f);
        if (pilot) {
            engine::logging::info("{} flies the {}", pilot->name, shipId);
            scripting::attachPilot(*world, game.getScripts().state(), player, pilotId);
        }
    }

    void SceneMain::runPilotHook(const engine::ecs::Entity victim, const int wave, const bool kill) {
        const auto* hooks = world->getECS().tryGetComponent<components::PilotHooks>(player);
        if (!hooks || state == State::GameOver) return;
        // a copy: the hook may change the ship's components
        const auto hook = kill ? hooks->onKill : hooks->onWaveStarted;
        if (!hook) return;
        components::PilotContext context{.world = *world, .ship = player, .victim = victim, .wave = wave};
        hook(context);
    }

    void SceneMain::destroy() {
        connections.clear();
        world->clear();
        // the run's entities are all gone, and so are their ecs:state tables
        game.getScripts().forgetEntityState([](engine::ecs::Entity) { return false; });
        player = engine::ecs::NullEntity;
        // other scenes draw with the plain window view
        // (sized to the current window, so menus aren't stretched after a resize)
        auto& window = game.getMainWindow();
        window.setView(engine::utility::pixelView(sf::Vector2f(window.getSize())));
    }

    components::Health* SceneMain::playerHealth() const {
        return world->getECS().tryGetComponent<components::Health>(player);
    }

    std::optional<sf::Vector2f> SceneMain::playerPosition() const {
        return systems::positionOf(world->getECS(), player);
    }

    components::PickupReach* SceneMain::playerReach() const {
        return world->getECS().tryGetComponent<components::PickupReach>(player);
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
        debugOverlay.addFrame(elapsedTime);

        if (state == State::Playing) {
            simulation.run(elapsedTime, [this](const float deltaTime) {
                step(deltaTime);
                // the ship died (or Escape was pressed) during this step: stop here
                return state == State::Playing;
            });
        } else if (state == State::GameOver) {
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
        if (state != State::Playing) return;

        stats.timeSurvived += deltaTime;
        // a cleared wave opens the shop; the next wave waits until it is closed
        const auto& director = waves.getDirector();
        if (!shopOpen && !shop.empty() && director.betweenWaves() && director.waveNumber() > shopWave) openShop();
        waves.update(deltaTime, shopOpen, player);
    }

    void SceneMain::onEntityDied(const engine::Event::EntityDied& event) {
        // the entity is removed by a RemoveEntity queued after this event,
        // so its components can still be read here
        auto& ecs = world->getECS();
        if (!ecs.isEntityAlive(event.entity)) return;
        // copied first: spawning drops and effects adds components
        const auto position = systems::positionOf(ecs, event.entity);
        if (const auto* enemy = ecs.tryGetComponent<components::Enemy>(event.entity)) {
            // its Lua on_death first, while everything about it can still be read
            components::runEnemyHook(*enemy, &components::EnemyHooks::onDeath,
                                     {.world = *world, .entity = event.entity, .killer = event.killer});
        }
        // looked up again: the hook may have changed the enemy's components
        if (const auto* enemy = ecs.tryGetComponent<components::Enemy>(event.entity); enemy && state != State::GameOver) {
            stats.score += enemy->scoreValue;
            ++stats.kills;
            const auto* definition = catalog.findEnemy(enemy->definitionId);
            if (definition && position) factory.dropLoot(*definition, *position);
            // the pilot's on_kill, while the enemy is still there to look at
            if (event.killer == player && player != engine::ecs::NullEntity) runPilotHook(event.entity, 0, true);
        }
        // a body's kind may leave something behind (a rock its scrap and smaller rocks)
        scripting::bodyDied(*world, game.getScripts(), event.entity, event.killer);
        // the entity is still there, so its own "death" effects (explosion, sound) can find it
        systems::triggerAction(*world, "death", event.entity, position, {.source = event.killer});
    }

    bool SceneMain::collectPickup(const components::Pickup& pickup) {
        if (pickup.scrap > 0) {
            // the pilot's scrap_gain; what it adds beyond whole pieces is kept for the next one
            const auto* pilot = world->getECS().tryGetComponent<components::PilotStats>(player);
            scrapFraction += static_cast<float>(pickup.scrap) * (pilot ? std::max(0.f, pilot->scrapGain) : 1.f);
            const int gained = static_cast<int>(scrapFraction);
            scrapFraction -= static_cast<float>(gained);
            scrap += gained;
            systems::triggerAction(*world, "pickup_scrap", player);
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
        systems::triggerAction(*world, "pickup", player);
        engine::logging::info("Picked up {}", name);
        return true;
    }

    void SceneMain::throwItem(const inventory::SlotAddress& source, const sf::Vector2f releasedAt) {
        if (state != State::Playing) return;
        const auto ship = playerPosition();
        if (!ship || systems::isDead(world->getECS(), player)) return;
        const auto aim = game.getMainWindow().mapPixelToCoords(sf::Vector2i(releasedAt), world->getCamera());
        auto direction = aim - *ship;
        direction = direction.lengthSquared() > 1.f ? direction.normalized() : sf::Vector2f{0.f, -1.f};
        // it leaves from just outside the hull and glides towards the mouse
        constexpr float throwOffset = 28.f;
        const auto start = *ship + direction * throwOffset;
        const auto* reach = playerReach();
        const auto velocity = direction * (reach ? reach->tuning : components::PickupTuning{}).throwSpeed;

        // item: the spell or turret taken out of the inventory, if there was one
        const auto toss = [&](auto item) {
            if (!item) return;
            inventoryPanel.showMessage("Threw out " + item->getName() + ". Fly close and press E to pick it up again.");
            systems::triggerAction(*world, "throw_item", factory.spawnItem(std::move(*item), start, velocity));
        };
        if (source.holdsSpell()) {
            toss(inventory.takeSpell(source));
        } else {
            toss(inventory.takeTurret(source.index));
        }
    }

    void SceneMain::enterGameOver() {
        if (state == State::GameOver) return;
        state = State::GameOver;
        simulation.reset();
        engine::logging::info("Player ship destroyed: score {}, {} kills, survived {}, wave {}", stats.score, stats.kills,
                              ui::formatTime(stats.timeSurvived), waves.getDirector().waveNumber());
        newBestScore = bestScore.submit(stats.score);
    }

    void SceneMain::setPaused(const bool paused) {
        if (paused && state == State::Playing) {
            state = State::Paused;
        } else if (!paused && state == State::Paused) {
            state = State::Playing;
            // don't make up for the paused time with a burst of steps
            simulation.reset();
        }
    }

    void SceneMain::openShop() {
        shopOpen = true;
        shopWave = waves.getDirector().waveNumber();
        shop.open(engine::utility::random().engine());
        shopMessage.clear();
        systems::triggerAction(*world, "shop_open", engine::ecs::NullEntity);
        engine::logging::info("Wave {} cleared; shop open with {} scrap", shopWave, scrap);
    }

    bool SceneMain::deliver(const ShopItem& item) {
        if (item.kind == ShopItemKind::Spell) {
            const auto* spell = catalog.findSpell(item.id);
            return spell && inventory.storeSpell(*spell);
        }
        // a turret comes with its usual spells loaded
        const auto* turret = catalog.findTurret(item.id);
        return turret && inventory.storeTurret(*turret);
    }

    void SceneMain::runShopAction() {
        if (!pendingShopAction) return;
        const auto action = *std::exchange(pendingShopAction, std::nullopt);
        if (!shopOpen || state != State::Playing) return;

        using Kind = ui::ShopChoice::Kind;
        switch (action.kind) {
            case Kind::Buy: {
                if (!shop.canBuy(action.offer, scrap)) return;
                const auto& item = shop.getOffers()[action.offer].item;
                if (!deliver(item)) {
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
                systems::triggerAction(*world, "shop_repair", player);
                break;
            }
            case Kind::Reroll:
                if (shop.reroll(scrap, engine::utility::random().engine())) shopMessage.clear();
                break;
            case Kind::Close:
                shopOpen = false;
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

    void SceneMain::drawWorld(const float elapsedTime) {
        auto& window = game.getMainWindow();
        auto& pipeline = game.getRenderPipeline();
        updateCamera(elapsedTime, false);
        pipeline.update(elapsedTime);
        // Lua's effects.every_frame functions, e.g. to drive a shader from the ship's health
        systems::runFrameHooks(game, elapsedTime);

        // the world goes into the pipeline's targets and comes out post-processed;
        // the indicators (and later the UI) are drawn onto the window over it
        if (pipeline.begin(window.getSize(), world->getCamera())) {
            starfield.draw(pipeline.scene(), world->getCamera());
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
        // not the frozen ones out in loaded chunks
        world->getECS().view<components::Enemy, engine::components::Transform>(engine::ecs::exclude<engine::components::Dormant>).each(
            [this](const engine::ecs::Entity, const components::Enemy&, const engine::components::Transform& transform) {
                indicatorPositions.push_back(transform.getPosition());
            });
        graphics::drawOffscreenIndicators(game.getMainWindow(), world->getCamera(), indicatorPositions);
    }

    void SceneMain::drawPickupPrompt(nk_context* ctx, const sf::Vector2u window) const {
        if (state != State::Playing || engine::ui::Console::isOpen()) return;
        const auto* reach = playerReach();
        if (!reach || !reach->inReach) return;
        auto& ecs = world->getECS();
        const auto* pickup = ecs.tryGetComponent<components::Pickup>(*reach->inReach);
        const auto* transform = ecs.tryGetComponent<engine::components::Transform>(*reach->inReach);
        if (!pickup || pickup->taken || !transform) return;

        const auto center = sf::Vector2f(game.getMainWindow().mapCoordsToPixel(transform->getPosition(),
                                                                                 world->getCamera()));
        const bool room = pickup->spell    ? inventory.hasFreeSpellSlot()
                        : pickup->turret   ? inventory.hasFreeTurretMount()
                                           : true;
        ui::drawPickupPrompt(ctx, window, center, *pickup, room);
    }

    void SceneMain::drawUI(nk_context* ctx) {
        const auto window = game.getMainWindow().getSize();
        const bool playing = state == State::Playing;
        const bool shopShown = shopOpen && playing;
        // the inventory takes the mouse only while playing (and not while typing in the
        // console), and never through the shop
        inventoryPanel.setEnabled(playing && !engine::ui::Console::isOpen());
        inventoryPanel.setBlocker(shopShown ? std::optional(ui::GameHud::shopBounds(window)) : std::nullopt);
        inventoryPanel.update();
        SceneBase::drawUI(ctx); // the inventory

        const auto hull = playerHull();
        hud.drawStatus(ctx, window, {.hull = hull, .stats = stats, .waves = waves.getDirector(),
                                     .bestScore = bestScore.get(), .scrap = scrap, .shopOpen = shopOpen});
        if (const auto* abilities = world->getECS().tryGetComponent<components::Abilities>(player); abilities && hull.present && !hull.dead) {
            abilityReadings.clear();
            for (const auto& ability : abilities->list) {
                abilityReadings.push_back({.name = ability.name,
                                           .key = std::string(engine::utility::enumIdentifier(ability.key)),
                                           .readiness = ability.readiness(),
                                           .remaining = ability.remaining,
                                           .active = ability.active});
            }
            hud.drawAbilities(ctx, window, abilityReadings);
        }
        if (world->debugDraw) debugOverlay.draw(ctx, hud, *world, game.getMainWindow());
        // "Press E to pick up ..." over the item the ship is next to (under the shop)
        drawPickupPrompt(ctx, window);
        if (shopShown) {
            if (auto choice = hud.drawShop(ctx, window,
                                           {.shop = shop, .wave = shopWave, .scrap = scrap, .hull = hull,
                                            .spellRoom = inventory.hasFreeSpellSlot(),
                                            .mountRoom = inventory.hasFreeTurretMount(), .message = shopMessage})) {
                pendingShopAction = choice;
            }
        }
        // the hovered item's card, or the item being dragged, in front of the panels above
        inventoryPanel.drawOverlay(ctx, window);

        if (!playing) {
            const auto choice = hud.drawRunMenu(ctx, window, {.gameOver = state == State::GameOver, .stats = stats,
                                                              .wave = waves.getDirector().waveNumber(),
                                                              .bestScore = bestScore.get(), .newBestScore = newBestScore});
            if (choice != ui::RunMenuChoice::None) pendingAction = choice;
        }
    }

    void SceneMain::dispatchWorldEvents() {
        world->getEventDispatcher().drainInto(game.getEvents());
    }
}
