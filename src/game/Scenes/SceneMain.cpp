#include "game/Scenes/SceneMain.h"
#include "game/Run/RunEvents.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <exception>
#include <format>
#include <memory>
#include <sstream>
#include <tuple>
#include <utility>
#include <vector>

#include <lua.hpp>
#include <sol/sol.hpp>

#include "engine/ECS/Body.h"
#include "engine/Spatial/ChunkMember.h"
#include "engine/Physics/Rigidbody.h"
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
#include "ui/Console.h"
#include "engine/Files/DataPath.h"
#include "engine/Core/Log.h"
#include "engine/Core/Math.h"
#include "engine/Core/Random.h"
#include "engine/Core/Reflection.h"
#include "game/Saves/Profiles.h"
#include "game/Saves/RunState.h"
#include "game/Saves/Stats.h"
#include "game/Pilots/PilotCards.h"
#include "game/Inventory/ItemInfo.h"
#include "game/Inventory/Spell.h"
#include "game/Inventory/Turret.h"
#include "ui/Graph/Model.h"
#include "ui/Nuklear/nuklear_config.h"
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
#include "game/Inventory/ItemInfo.h"
#include "game/Screens/ItemLook.h"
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
          icons(game) {
        registerSystems();
        installSpawners();
        shop.setCatalog(catalog.getShopItems());
        // locked things (in this run's save file) never drop and aren't sold
        lootAvailable = [this](const run::LootDrop::Kind kind, const std::string_view id) { return isAvailable(kind, id); };
        shop.setAvailable([this](const run::ShopItemKind kind, const std::string& id) {
            return isAvailable(kind == run::ShopItemKind::Turret ? run::LootDrop::Kind::Turret : run::LootDrop::Kind::Spell, id);
        });
        // what the shop offers comes from the "shop" loot table, when there is one
        if (catalog.getLoot().hasTable("shop")) {
            shop.setPicker([this](const std::size_t count) { return pickShopOffers(count); });
        }
        emptyLoadout = inventory.saveLoadout();
    }

    void SceneMain::registerSystems() {
        // first, so the chunks are generated, woken and frozen before anything moves
        world->registerSystem<engine::spatial::ChunkStreamingSystem>(world::chunkHooks(
            *world, game.getScripts(), catalog.getChunkGenerators(), catalog.getStructures(),
            // a saved run's spells and turrets lying in space
            [this](const engine::spatial::EntityRecipe& recipe) -> engine::ecs::Entity {
                const auto item = saves::readItemData(recipe.data);
                if (!item) return engine::ecs::NullEntity;
                if (item->spell) {
                    if (auto spell = saves::loadSpell(catalog, *item->spell)) {
                        return factory.spawnItem(std::move(*spell), recipe.position, recipe.velocity, recipe.life);
                    }
                } else if (item->turret) {
                    if (auto turret = saves::loadTurret(catalog, *item->turret)) {
                        return factory.spawnItem(std::move(*turret), recipe.position, recipe.velocity, recipe.life);
                    }
                }
                return engine::ecs::NullEntity;
            }));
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
        world->registerSystem<ship::TurretSystem>(inventory, game.getUi());
        world->registerSystem<enemies::EnemyWeaponSystem>();
        world->registerSystem<inventory::PickupSystem>([this](const inventory::Pickup& pickup) { return collectPickup(pickup); });
        // presentation: these keep going after game over (see update)
        world->registerSystem<engine::graphics::AnimationSystem>();
        world->registerSystem<drawing::TintSystem>();
        world->registerSystem<drawing::ShaderEffectSystem>();
        world->registerSystem<engine::graphics::LightingSystem>();
        world->registerSystem<drawing::DrawingSystem>();
    }

    void SceneMain::installSpawners() {
        // summoners, enemies that split on death...: full health, facing the ship.
        // Logged, and NullEntity, when there are no enemies at all or it fails.
        spawners.enemy = [this](const std::string& id, const sf::Vector2f position) -> engine::ecs::Entity {
            const auto* definition = catalog.findEnemy(id);
            if (!definition) {
                engine::log::writeOnce<engine::log::Level::Warn>("spawn_enemy " + id, "spawn_enemy: no enemy '{}'", id);
                return engine::ecs::NullEntity;
            }
            try {
                return factory.createEnemy(*definition, position, 1.f, playerPosition());
            } catch (const std::exception& error) {
                engine::log::writeOnce<engine::log::Level::Error>(
                    "spawn_enemy failed " + id, "spawn_enemy '{}' failed: {}", id, error.what());
                return engine::ecs::NullEntity;
            }
        };
        // body kinds defined in Lua: chunk generators, structures, world:spawn_body
        spawners.body = [this](const std::string& kind, const sf::Vector2f position,
                               const engine::ecs::Placement& placement) -> engine::ecs::Entity {
            return world::makeBody(*world, game.getScripts(), kind, position, placement);
        };
        // chunk generators' caches, scripted rewards
        spawners.scrap = [this](const int value, const sf::Vector2f position, const float life) {
            return factory.spawnScrap(value, position, life);
        };
        // a loot table rolled from Lua (rocks, caches): what lies in space rolls by distance
        spawners.loot = [this](const std::string& table, const sf::Vector2f position, const std::optional<int> tier,
                               const float life) {
            auto context = lootContext(position, true);
            context.tier = tier;
            return factory.spawnLoot(table, position, context, life);
        };
        world->getServices().provide(spawners);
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
                default:
                    controlPressed(sf::Event(key));
                    break;
            }
        });
        listen<sf::Event::MouseButtonPressed>([this](const sf::Event::MouseButtonPressed& press) {
            // a click on a view is the view's
            if (game.getUi().capturesPointer(sf::Vector2f(press.position))) return;
            controlPressed(sf::Event(press));
        });
        listen<sf::Event::FocusLost>([this](const sf::Event::FocusLost&) {
            if (state == State::Playing && game.getSettings()->gameplay.pause_unfocused) setPaused(true);
        });
    }

    void SceneMain::controlPressed(const sf::Event& event) {
        if (state != State::Playing) return;
        const auto& controls = game.getControls();
        // the loadout: every slot, drag and drop; the game keeps running
        if (controls.pressedBy("loadout", event)) loadoutOpen = !loadoutOpen;
        // picks up the item the prompt names (on the next step)
        if (controls.pressedBy("interact", event)) {
            if (auto* reach = playerReach()) reach->interactRequested = true;
        }
    }

    void SceneMain::init() {
        // every run starts from an empty world, whatever the last run left behind
        world->clear();
        game.getRenderPipeline().clearScreenEffects();
        game.startPostEffects();
        simulation.reset();
        hud = game.getUi().show("hud");
        installRunApi();
        state = State::Playing;
        stats = {};
        newBestScore = false;
        scrap = 0;
        scrapFraction = 0.f;
        shopOpen = false;
        shopWave = 0;
        shopMessage.clear();
        pendingAction = MenuAction::None;
        pendingShopAction.reset();
        runCounters.clear();
        damageDealt = damageTaken = distanceFlown = 0.f;
        lastShipPosition.reset();
        lastHitBy.clear();
        lostTo.clear();
        fallen.clear();
        overlayWasOpen = false;
        reportNumbers.clear();
        reportKills.clear();
        reportLostTo = {};
        reportPortrait.clear();

        // the save file and slot the menus chose; a saved run to carry on with, if asked
        auto& setup = game.getRunSetup();
        auto& profiles = game.getProfiles();
        runProfile = profiles.get(setup.profile) ? setup.profile : -1;
        runSlot = runProfile >= 0 && setup.slot >= 0 && setup.slot < saves::SlotCount ? setup.slot : -1;
        if (runSlot < 0) runProfile = -1;
        std::optional<saves::RunSave> resumed;
        if (setup.resume && runProfile >= 0) {
            resumed = profiles.loadRun(runProfile, runSlot);
            if (!resumed) engine::log::warn("No saved run in slot {}; starting a new one", runSlot + 1);
        }
        // Restart (and the next run) start over
        setup.resume = false;
        if (const auto* saveFile = profile()) bestScore = std::max(bestScore, saveFile->bestScore);
        timeCounted = 0.f;
        savedWave = 0;

        // every run gets its own seed, logged so the run can be played again (L12)
        const std::uint64_t fixedSeed = game.getSettings()->gameplay.seed;
        runSeed = resumed ? resumed->seed : fixedSeed != 0 ? fixedSeed : engine::core::Random::freshSeed();
        engine::core::random().reseed(runSeed);
        engine::log::info("Run seed {}{}", runSeed,
                              resumed ? " (carried on)" : fixedSeed != 0 ? " (fixed in settings.json)" : "");

        if (resumed) setup.pilot = resumed->pilot;
        pilotId = choosePilot();
        if (resumed) {
            inventory.restoreLoadout(emptyLoadout);
            saves::loadInventory(catalog, *resumed, inventory);
        } else {
            equipPilot();
        }
        loadoutOpen = false;
        pendingThrows.clear();
        subscribe();
        createPlayer(!resumed);
        if (resumed) {
            restoreRun(*resumed);
        } else {
            // the chunks are seeded from the run seed and counted from where the ship starts
            auto& chunks = world->getChunks();
            chunks.reset(runSeed, chunks.getGrid().coordOf(playerPosition().value_or(sf::Vector2f{})));
            waves.start();
        }
        // start centred on the ship so enemies spawn around it and the first frame
        // doesn't swoop in from the old view
        updateCamera(0.f, true);

        if (!resumed) {
            if (auto* saveFile = profile()) ++saveFile->runsStarted;
            count(saves::counterKey(saves::counter::Runs, pilotId));
            // the slot holds the run from its first moment: Continue starts it over
            saveRun();
        }
        // what the ship starts with counts as found
        markFound(saves::PilotKind, pilotId);
        const auto kit = inventory.saveLoadout();
        for (const auto& spell : kit.spells) {
            if (spell) markFound(*spell);
        }
        for (const auto& turret : kit.turrets) {
            if (turret) markFound(*turret);
        }
        toasts.clear();
        checkUnlocks();
    }

    bool SceneMain::isAvailable(const run::LootDrop::Kind kind, const std::string_view id) const {
        return saves::isAvailable(profile(), kind == run::LootDrop::Kind::Turret ? saves::TurretKind : saves::SpellKind, id,
                                  catalog.lockedHint(kind, id));
    }

    void SceneMain::checkUnlocks() {
        if (runProfile < 0) return;
        (void)saves::checkUnlocks(game.getScripts().state(), game.getProfiles(), runProfile);
        // Steam's achievements go by the same save file (nothing runs without Steam)
        (void)saves::checkAchievements(game.getScripts().state(), game.getProfiles(), runProfile, game.getSteam());
    }

    void SceneMain::announceUnlocks() {
        for (const auto& [index, kind, id] : game.getProfiles().takeNews()) {
            if (index != runProfile) continue;
            std::string name = id;
            if (kind == saves::SpellKind) {
                if (const auto* spell = catalog.findSpell(id)) name = spell->getName();
            } else if (kind == saves::TurretKind) {
                if (const auto* turret = catalog.findTurret(id)) name = turret->getName();
            } else if (const auto pilot = pilots::readPilot(game.getScripts().state(), id)) {
                name = pilot->name;
            }
            constexpr float ToastSeconds = 5.f;
            toasts.push_back({.text = std::format("UNLOCKED {}: {}", kind, name), .timeLeft = ToastSeconds});
            drawing::triggerAction(*world, "unlock", engine::ecs::NullEntity);
        }
    }

    void SceneMain::markFound(const std::string_view kind, const std::string_view id) {
        if (auto* saveFile = profile(); saveFile && !id.empty()) (void)saves::markFound(*saveFile, kind, id);
    }

    void SceneMain::markFound(const inventory::Spell& spell) { markFound(saves::SpellKind, spell.getId()); }

    void SceneMain::markFound(const inventory::Turret& turret) {
        markFound(saves::TurretKind, turret.getId());
        // its spells came with it
        for (const auto& spell : turret.getSpells()) {
            if (spell) markFound(*spell);
        }
    }

    saves::ProfileData* SceneMain::profile() const {
        return runProfile >= 0 ? game.getProfiles().get(runProfile) : nullptr;
    }

    void SceneMain::countPlayTime() {
        auto* saveFile = profile();
        if (!saveFile) return;
        saveFile->playTime += std::max(0.f, stats.timeSurvived - timeCounted);
        // the pilot's flying time in whole seconds: those crossed since the last call
        const auto whole = [](const float seconds) { return static_cast<int>(std::floor(std::max(0.f, seconds))); };
        saves::addCounter(saveFile->counters, saves::counterKey(saves::counter::Time, pilotId),
                          whole(stats.timeSurvived) - whole(timeCounted));
        timeCounted = stats.timeSurvived;
    }

    saves::RunSave SceneMain::captureRun() {
        auto& ecs = world->getECS();
        auto& chunks = world->getChunks();
        saves::RunSave run;
        const auto pilot = pilots::readPilot(game.getScripts().state(), pilotId);
        const auto& director = waves.getDirector();
        run.summary = {.pilot = pilotId,
                       .pilotName = pilot ? pilot->name : pilotId,
                       .wave = director.waveNumber(),
                       .score = stats.score,
                       .time = stats.timeSurvived,
                       .savedAt = saves::nowText()};
        run.pilot = pilotId;
        run.seed = runSeed;
        std::ostringstream randomState;
        randomState << engine::core::random().engine();
        run.random = randomState.str();
        run.originX = chunks.getOrigin().x;
        run.originY = chunks.getOrigin().y;

        run.score = stats.score;
        run.kills = stats.kills;
        run.time = stats.timeSurvived;
        run.scrap = scrap;
        run.scrapFraction = scrapFraction;
        run.counters = runCounters;

        const auto progress = director.progress();
        run.waveIndex = progress.waveIndex;
        run.loop = progress.loop;
        run.wavesStarted = progress.wavesStarted;
        run.pauseLeft = progress.pauseLeft;

        run.shopOpen = shopOpen;
        run.shopWave = shopWave;
        run.shopRerolls = shop.getRerolls();
        for (const auto& [item, sold] : shop.getOffers()) {
            run.shopOffers.push_back({.turret = item.kind == run::ShopItemKind::Turret, .id = item.id, .sold = sold});
        }

        if (const auto* transform = ecs.tryGetComponent<engine::ecs::Transform>(player)) {
            run.ship.position = {transform->getPosition().x, transform->getPosition().y};
            run.ship.rotation = transform->getRotation().asDegrees();
        }
        if (const auto* body = ecs.tryGetComponent<engine::physics::Rigidbody>(player)) {
            run.ship.velocity = {body->velocity.x, body->velocity.y};
        }
        if (const auto* health = playerHealth()) {
            run.ship.health = health->current;
            run.ship.invulnerable = health->invulnerableFor;
        }
        if (const auto* pilotStats = ecs.tryGetComponent<pilots::PilotStats>(player)) {
            run.ship.damage = pilotStats->damage;
            run.ship.fireRate = pilotStats->fireRate;
            run.ship.manaRecharge = pilotStats->manaRecharge;
            run.ship.scrapGain = pilotStats->scrapGain;
        }
        if (const auto* abilities = ecs.tryGetComponent<ship::Abilities>(player)) {
            for (const auto& ability : abilities->list) {
                run.ship.abilities.push_back({.name = ability.name, .remaining = ability.remaining, .active = ability.active});
            }
        }
        saves::saveInventory(inventory, run);

        // the world: every chunk filled so far and everything in it, plus what lies in a
        // filled chunk without being a member of it (drops from wave enemies)
        std::size_t skipped = 0;
        auto records = chunks.exportChunks(ecs, &saves::describeForSave, &skipped);
        std::vector<engine::ecs::Entity> loose;
        ecs.view<engine::ecs::Transform>().each([&](const engine::ecs::Entity entity, const engine::ecs::Transform&) {
            if (entity != player && !ecs.hasComponent<engine::spatial::ChunkMember>(entity)) loose.push_back(entity);
        });
        for (const auto entity : loose) {
            auto recipe = saves::describeForSave(ecs, entity);
            if (!recipe) continue; // shots, the turrets on the ship, effects
            const auto coord = chunks.getGrid().coordOf(recipe->position);
            const auto record = std::ranges::find(records, coord, &engine::spatial::ChunkRecord::coord);
            if (record == records.end()) {
                ++skipped; // out where no chunk was filled yet: nothing to put it in
                continue;
            }
            record->recipes.push_back(std::move(*recipe));
        }
        if (skipped > 0) engine::log::info("Saving the run left out {} things it can't keep", skipped);
        run.chunks = saves::toSave(records);
        return run;
    }

    void SceneMain::saveRun() {
        if (!profile()) return;
        countPlayTime();
        const auto run = captureRun();
        if (game.getProfiles().saveRun(runProfile, runSlot, run)) {
            engine::log::info("Run saved in slot {} (wave {}, {} chunks)", runSlot + 1, run.summary.wave, run.chunks.size());
        }
    }

    void SceneMain::restoreRun(const saves::RunSave& run) {
        auto& chunks = world->getChunks();
        // every chunk comes back from what was saved of it; the rest is generated as usual
        chunks.importChunks(run.seed, {run.originX, run.originY}, saves::fromSave(run.chunks));
        waves.resume({.waveIndex = static_cast<std::size_t>(run.waveIndex),
                      .loop = run.loop,
                      .wavesStarted = run.wavesStarted,
                      .pauseLeft = run.pauseLeft});
        savedWave = waves.getDirector().waveNumber();

        stats = {.score = run.score, .kills = run.kills, .timeSurvived = run.time};
        timeCounted = run.time;
        scrap = run.scrap;
        scrapFraction = run.scrapFraction;
        runCounters = run.counters;
        shopWave = run.shopWave;
        shopOpen = run.shopOpen && !shop.empty();
        std::vector<run::ShopOffer> offers;
        for (const auto& offer : run.shopOffers) {
            offers.push_back({.item = {.kind = offer.turret ? run::ShopItemKind::Turret : run::ShopItemKind::Spell, .id = offer.id},
                              .sold = offer.sold});
        }
        shop.restore(offers, run.shopRerolls);
        restoreShip(run.ship);

        // last: the run's random stream as it was, so what follows rolls on from there
        std::istringstream randomState(run.random);
        engine::core::Random::Engine engine;
        if (randomState >> engine) engine::core::random().restore(engine, run.seed);
        engine::log::info("Carrying on the run in slot {}: wave {}, {} chunks", runSlot + 1, run.wavesStarted,
                              run.chunks.size());
    }

    void SceneMain::restoreShip(const saves::ShipSave& saved) {
        auto& ecs = world->getECS();
        if (auto* transform = ecs.tryGetComponent<engine::ecs::Transform>(player)) {
            transform->setPosition({saved.position.x, saved.position.y});
            transform->setRotation(sf::degrees(saved.rotation));
        }
        if (auto* body = ecs.tryGetComponent<engine::physics::Rigidbody>(player)) {
            body->velocity = {saved.velocity.x, saved.velocity.y};
        }
        if (auto* health = playerHealth()) {
            health->current = std::clamp(saved.health, 1.f, health->max);
            health->invulnerableFor = std::max(0.f, saved.invulnerable);
        }
        if (auto* pilotStats = ecs.tryGetComponent<pilots::PilotStats>(player)) {
            *pilotStats = {.damage = saved.damage, .fireRate = saved.fireRate, .manaRecharge = saved.manaRecharge,
                      .scrapGain = saved.scrapGain};
        }
        if (auto* abilities = ecs.tryGetComponent<ship::Abilities>(player)) {
            for (const auto& [name, remaining, active] : saved.abilities) {
                if (auto* ability = abilities->find(name)) {
                    ability->remaining = std::max(0.f, remaining);
                    // a running ability still ends (its on_end undoes what its use did)
                    ability->active = std::max(0.f, active);
                }
            }
        }
    }

    void SceneMain::recordRunLost() {
        auto* saveFile = profile();
        if (!saveFile) return;
        countPlayTime();
        const auto pilot = pilots::readPilot(game.getScripts().state(), pilotId);
        saves::recordRunLost(*saveFile, {.pilot = pilotId,
                                         .pilotName = pilot ? pilot->name : pilotId,
                                         .wave = waves.getDirector().waveNumber(),
                                         .score = stats.score,
                                         .kills = stats.kills,
                                         .time = stats.timeSurvived,
                                         .scrap = saves::counterValue(runCounters, saves::counter::ScrapCollected),
                                         .lostTo = lostTo,
                                         .endedAt = saves::nowText()});
        // a rule may wait for a lost run (or the records it set)
        checkUnlocks();
        announceUnlocks();
        // the run is over: the slot is free again (and the save file is written)
        game.getProfiles().eraseRun(runProfile, runSlot);
        runProfile = runSlot = -1;
    }

    void SceneMain::count(const std::string_view key, const int amount) {
        saves::addCounter(runCounters, key, amount);
        if (auto* saveFile = profile()) saves::addCounter(saveFile->counters, key, amount);
    }

    std::string SceneMain::causeOf(const engine::ecs::Entity source) const {
        if (source == engine::ecs::NullEntity) return std::string(saves::UnknownCause);
        auto& ecs = world->getECS();
        if (!ecs.isEntityAlive(source)) {
            // destroyed by now: what it was, if it was an enemy destroyed lately
            const auto found = std::ranges::find(fallen, source, &std::pair<engine::ecs::Entity, std::string>::first);
            return found != fallen.end() ? found->second : std::string(saves::UnknownCause);
        }
        if (source == player) return std::string(saves::SelfCause);
        if (const auto* enemy = ecs.tryGetComponent<enemies::Enemy>(source)) return enemy->definitionId;
        if (const auto* body = ecs.tryGetComponent<engine::ecs::Body>(source)) return body->kind;
        return std::string(saves::UnknownCause);
    }

    void SceneMain::onEntityDamaged(const combat::EntityDamaged& event) {
        if (state == State::GameOver || player == engine::ecs::NullEntity) return;
        const auto whole = [](float& pending) {
            const int amount = static_cast<int>(pending);
            pending -= static_cast<float>(amount);
            return amount;
        };
        // a hit counts at most the target's whole health, so a script's ecs:damage(e, 1e9)
        // isn't a billion (the target is still there: its removal comes after this event)
        constexpr float MostPerHit = 1e6f;
        float amount = std::clamp(event.amount, 0.f, MostPerHit);
        if (const auto* health = world->getECS().tryGetComponent<combat::Health>(event.entity)) {
            amount = std::min(amount, health->max);
        }
        if (event.entity == player) {
            lastHitBy = causeOf(event.source);
            damageTaken += amount;
            count(saves::counter::DamageTaken, whole(damageTaken));
        } else if (event.source == player) {
            damageDealt += amount;
            count(saves::counter::DamageDealt, whole(damageDealt));
        }
    }

    void SceneMain::countDistance() {
        const auto position = playerPosition();
        if (!position) return;
        if (lastShipPosition) {
            // a jump (an ability's blink, a run carried on) isn't flying
            constexpr float MostPerStep = 200.f;
            const float moved = (*position - *lastShipPosition).length();
            if (moved < MostPerStep) distanceFlown += moved;
            const int whole = static_cast<int>(distanceFlown);
            distanceFlown -= static_cast<float>(whole);
            count(saves::counter::Distance, whole);
        }
        lastShipPosition = position;
    }

    void SceneMain::buildReport() {
        using Format = StatNumber::Format;
        namespace counter = saves::counter;
        const auto pilot = pilots::readPilot(game.getScripts().state(), pilotId);
        reportPilot = pilot ? pilot->name : pilotId;
        reportPortrait.clear();
        if (pilot) {
            // its portrait, else its ship
            const auto card = pilots::describePilot(game, *pilot, -1);
            reportPortrait = card.portrait.empty() ? card.ship : card.portrait;
        }
        const auto value = [this](const std::string_view key) { return static_cast<double>(saves::counterValue(runCounters, key)); };
        reportNumbers = {
            {.name = "TIME ADRIFT", .value = stats.timeSurvived, .format = Format::Time},
            {.name = "WAVE REACHED", .value = static_cast<double>(waves.getDirector().waveNumber())},
            {.name = "SCORE", .value = static_cast<double>(stats.score), .note = newBestScore ? "NEW BEST" : ""},
            {.name = "SCRAP RECOVERED", .value = value(counter::ScrapCollected)},
            {.name = "DAMAGE DEALT", .value = value(counter::DamageDealt)},
            {.name = "DISTANCE FLOWN", .value = value(counter::Distance), .format = Format::Distance},
        };
        reportKills.clear();
        for (const auto& [id, kills] : saves::countsOf(runCounters, counter::Kills)) reportKills.push_back(icons.tally(id, kills));
        reportLostTo = icons.tally(lostTo, 1);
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
        const auto pilot = pilots::readPilot(game.getScripts().state(), pilotId);
        catalog.equip(inventory, pilot && pilot->turrets ? *pilot->turrets : catalog.getStartingTurrets(),
                      pilot && pilot->spells ? *pilot->spells : catalog.getStartingSpells());
    }

    void SceneMain::createPlayer(const bool runStarts) {
        // handling and health come from the ship file, read every run so they can be
        // tuned without rebuilding; then the pilot's stats change them
        const content::DefinitionLoader loader{game.getScripts(), game.getAssetManager()};
        const auto pilot = pilots::readPilot(game.getScripts().state(), pilotId);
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
        player = factory.createPlayer(ship, sf::Vector2f(game.getMainWindow().getSize()) / 2.f);
        if (pilot) {
            engine::log::info("{} flies the {}", pilot->name, shipId);
            pilots::attachPilot(*world, game.getScripts().state(), player, pilotId, runStarts);
        }
    }

    run::LootContext SceneMain::lootContext(const sf::Vector2f position, const bool inSpace) const {
        const auto& chunks = world->getChunks();
        return {.wave = waves.getDirector().waveNumber(),
                .distance = chunks.distanceFromOrigin(chunks.getGrid().coordOf(position)),
                .inSpace = inSpace,
                .tier = std::nullopt,
                .available = &lootAvailable};
    }

    std::vector<std::pair<run::ShopItemKind, std::string>> SceneMain::pickShopOffers(const std::size_t count) const {
        std::vector<std::pair<run::ShopItemKind, std::string>> picked;
        const auto context = lootContext(playerPosition().value_or(sf::Vector2f{}), false);
        auto& random = engine::core::random();
        // a few tries for every offer, since the table can give the same item twice
        for (std::size_t attempt = 0; attempt < count * 8 && picked.size() < count; ++attempt) {
            for (const auto& drop : catalog.getLoot().roll("shop", context, random)) {
                if (drop.kind == run::LootDrop::Kind::Scrap) continue;
                const std::pair item{drop.kind == run::LootDrop::Kind::Turret ? run::ShopItemKind::Turret : run::ShopItemKind::Spell, drop.id};
                if (picked.size() < count && !std::ranges::contains(picked, item)) picked.push_back(item);
            }
        }
        return picked;
    }

    void SceneMain::runPilotHook(const engine::ecs::Entity victim, const int wave, const bool kill) {
        const auto* hooks = world->getECS().tryGetComponent<ship::PilotHooks>(player);
        if (!hooks || state == State::GameOver) return;
        // a copy: the hook may change the ship's components
        const auto hook = kill ? hooks->onKill : hooks->onWaveStarted;
        if (!hook) return;
        ship::PilotContext context{.world = *world, .ship = player, .victim = victim, .wave = wave};
        hook(context);
    }

    void SceneMain::destroy() {
        // left mid-run (or the window closed): the slot keeps the run as it was last
        // saved, and the save file the time played since
        if (profile()) {
            countPlayTime();
            (void)game.getProfiles().save(runProfile);
        }
        connections.clear();
        removeRunApi();
        for (auto* view : {&hud, &shopView, &pauseView, &reportView, &promptView, &loadoutView, &debugView}) {
            game.getUi().hide(*view);
            *view = 0;
        }
        promptItem = nullptr;
        world->clear();
        // the run's entities are all gone, and so are their ecs:state tables
        game.getScripts().forgetEntityState([](engine::ecs::Entity) { return false; });
        player = engine::ecs::NullEntity;
        // other scenes draw with the plain window view
        // (sized to the current window, so menus aren't stretched after a resize)
        auto& window = game.getMainWindow();
        window.setView(engine::core::pixelView(sf::Vector2f(window.getSize())));
    }

    combat::Health* SceneMain::playerHealth() const {
        return world->getECS().tryGetComponent<combat::Health>(player);
    }

    std::optional<sf::Vector2f> SceneMain::playerPosition() const {
        return combat::positionOf(world->getECS(), player);
    }

    inventory::PickupReach* SceneMain::playerReach() const {
        return world->getECS().tryGetComponent<inventory::PickupReach>(player);
    }

    screens::HullReading SceneMain::playerHull() const {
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
        // what was dragged out of the loadout goes into space where it was let go
        for (const auto& [source, releasedAt] : std::exchange(pendingThrows, {})) {
            if (state == State::Playing) throwItem(source, releasedAt);
        }
        announceUnlocks();
        // the Steam overlay opening pauses the run
        const bool overlayOpen = game.getSteam().overlayOpen();
        if (overlayOpen && !overlayWasOpen) setPaused(true);
        overlayWasOpen = overlayOpen;
        for (auto& toast : toasts) toast.timeLeft -= elapsedTime;
        std::erase_if(toasts, [](const Toast& toast) { return toast.timeLeft <= 0.f; });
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
        countDistance();
        // a cleared wave opens the shop; the next wave waits until it is closed
        const auto& director = waves.getDirector();
        if (!shopOpen && !shop.empty() && director.betweenWaves() && director.waveNumber() > shopWave) openShop();
        // a cleared wave is where the run is saved: nothing of the wave is left, and the
        // shop's offers are in
        if (director.betweenWaves() && director.waveNumber() > savedWave) {
            savedWave = director.waveNumber();
            count(saves::counter::WavesCleared);
            count(saves::counterKey(saves::counter::WavesCleared, pilotId));
            if (auto* saveFile = profile()) saveFile->bestWave = std::max(saveFile->bestWave, savedWave);
            checkUnlocks();
            saveRun();
        }
        waves.update(deltaTime, shopOpen, player);
    }

    void SceneMain::onEntityDied(const combat::EntityDied& event) {
        // the entity is removed by a RemoveEntity queued after this event,
        // so its components can still be read here
        auto& ecs = world->getECS();
        if (!ecs.isEntityAlive(event.entity)) return;
        // copied first: spawning drops and effects adds components
        const auto position = combat::positionOf(ecs, event.entity);
        // the ship: what destroyed it (what last hit it, when the killer can't be named)
        if (event.entity == player) {
            lostTo = causeOf(event.killer);
            if (lostTo == saves::UnknownCause && !lastHitBy.empty()) lostTo = lastHitBy;
        }
        if (const auto* enemy = ecs.tryGetComponent<enemies::Enemy>(event.entity)) {
            // its Lua on_death first, while everything about it can still be read
            enemies::runEnemyHook(*enemy, &enemies::EnemyHooks::onDeath,
                                     {.world = *world, .entity = event.entity, .killer = event.killer});
        }
        // looked up again: the hook may have changed the enemy's components
        if (const auto* enemy = ecs.tryGetComponent<enemies::Enemy>(event.entity); enemy && state != State::GameOver) {
            stats.score += enemy->scoreValue;
            ++stats.kills;
            // copied: dropping loot adds entities, which may move the enemy's components
            const std::string enemyId = enemy->definitionId;
            // remembered a while, for the shots it fired that are still flying
            constexpr std::size_t RememberFallen = 64;
            fallen.emplace_back(event.entity, enemyId);
            if (fallen.size() > RememberFallen) fallen.pop_front();
            const auto* definition = catalog.findEnemy(enemyId);
            // a chunk's enemy drops by how far out it was, a wave's by the wave
            const bool inSpace = ecs.hasComponent<engine::spatial::ChunkMember>(event.entity);
            if (definition && position) factory.dropLoot(*definition, *position, lootContext(*position, inSpace));
            // the pilot's on_kill, while the enemy is still there to look at
            if (event.killer == player && player != engine::ecs::NullEntity) {
                count(saves::counterKey(saves::counter::Kills, enemyId));
                count(saves::counter::Kills);
                runPilotHook(event.entity, 0, true);
                checkUnlocks();
            }
        }
        // a body the ship broke up (a rock)
        if (const auto* body = ecs.tryGetComponent<engine::ecs::Body>(event.entity);
            body && event.killer == player && player != engine::ecs::NullEntity && state != State::GameOver) {
            count(saves::counterKey(saves::counter::Destroyed, body->kind));
        }
        // a body's kind may leave something behind (a rock its scrap and smaller rocks)
        world::bodyDied(*world, game.getScripts(), event.entity, event.killer);
        // the entity is still there, so its own "death" effects (explosion, sound) can find it
        drawing::triggerAction(*world, "death", event.entity, position, {.source = event.killer});
    }

    bool SceneMain::collectPickup(const inventory::Pickup& pickup) {
        if (pickup.scrap > 0) {
            // the pilot's scrap_gain; what it adds beyond whole pieces is kept for the next one
            const auto* pilot = world->getECS().tryGetComponent<pilots::PilotStats>(player);
            scrapFraction += static_cast<float>(pickup.scrap) * (pilot ? std::max(0.f, pilot->scrapGain) : 1.f);
            const int gained = static_cast<int>(scrapFraction);
            scrapFraction -= static_cast<float>(gained);
            scrap += gained;
            count(saves::counter::ScrapCollected, gained);
            drawing::triggerAction(*world, "pickup_scrap", player);
            return true;
        }
        // an item: it goes back into the inventory just as it was thrown out
        std::string name;
        if (pickup.spell) {
            name = pickup.spell->getName();
            if (!inventory.storeSpell(*pickup.spell)) {
                game.getUi().showMessage("No free spell slot for " + name + ". Throw something out to make room.");
                return false;
            }
        } else if (pickup.turret) {
            name = pickup.turret->getName();
            if (!inventory.storeTurret(*pickup.turret)) {
                game.getUi().showMessage("No free turret mount for " + name + ". Throw one out to make room.");
                return false;
            }
        } else {
            return false;
        }
        if (pickup.spell) markFound(*pickup.spell);
        if (pickup.turret) markFound(*pickup.turret);
        count(saves::counter::ItemsPickedUp);
        game.getUi().showMessage("Picked up " + name + ".");
        drawing::triggerAction(*world, "pickup", player);
        engine::log::info("Picked up {}", name);
        return true;
    }

    void SceneMain::throwItem(const inventory::SlotAddress& source, const sf::Vector2f releasedAt) {
        if (state != State::Playing) return;
        const auto ship = playerPosition();
        if (!ship || combat::isDead(world->getECS(), player)) return;
        const auto aim = game.getMainWindow().mapPixelToCoords(sf::Vector2i(releasedAt), world->getCamera());
        auto direction = aim - *ship;
        direction = direction.lengthSquared() > 1.f ? direction.normalized() : sf::Vector2f{0.f, -1.f};
        // it leaves from just outside the hull and glides towards the mouse
        constexpr float throwOffset = 28.f;
        const auto start = *ship + direction * throwOffset;
        const auto* reach = playerReach();
        const auto velocity = direction * (reach ? reach->tuning : inventory::PickupTuning{}).throwSpeed;

        // item: the spell or turret taken out of the inventory, if there was one
        const auto toss = [&](auto item) {
            if (!item) return;
            game.getUi().showMessage("Threw out " + item->getName() + ". Fly close and press E to pick it up again.");
            drawing::triggerAction(*world, "throw_item", factory.spawnItem(std::move(*item), start, velocity));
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
        engine::log::info("Player ship destroyed: score {}, {} kills, survived {}, wave {}", stats.score, stats.kills,
                              screens::formatTime(stats.timeSurvived), waves.getDirector().waveNumber());
        newBestScore = stats.score > bestScore;
        bestScore = std::max(bestScore, stats.score);
        if (lostTo.empty()) lostTo = lastHitBy.empty() ? std::string(saves::UnknownCause) : lastHitBy;
        buildReport();
        recordRunLost();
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
        shop.open(engine::core::random().engine());
        shopMessage.clear();
        drawing::triggerAction(*world, "shop_open", engine::ecs::NullEntity);
        engine::log::info("Wave {} cleared; shop open with {} scrap", shopWave, scrap);
    }

    bool SceneMain::deliver(const run::ShopItem& item) {
        if (item.kind == run::ShopItemKind::Spell) {
            const auto* spell = catalog.findSpell(item.id);
            if (!spell || !inventory.storeSpell(*spell)) return false;
            markFound(*spell);
            return true;
        }
        // a turret comes with its usual spells loaded
        const auto* turret = catalog.findTurret(item.id);
        if (!turret || !inventory.storeTurret(*turret)) return false;
        markFound(*turret);
        return true;
    }

    void SceneMain::runShopAction() {
        if (!pendingShopAction) return;
        const auto action = *std::exchange(pendingShopAction, std::nullopt);
        if (!shopOpen || state != State::Playing) return;

        using Kind = ShopAction::Kind;
        switch (action.kind) {
            case Kind::Buy: {
                if (!shop.canBuy(action.offer, scrap)) return;
                const auto& item = shop.getOffers()[action.offer].item;
                if (!deliver(item)) {
                    shopMessage = "No room for " + item.name;
                    return;
                }
                shopMessage = "Bought " + item.name;
                engine::log::info("Bought {} for {} scrap", item.name, item.price);
                shop.buy(action.offer, scrap);
                count(saves::counter::ItemsBought);
                count(saves::counter::ScrapSpent, item.price);
                drawing::triggerAction(*world, "shop_buy", engine::ecs::NullEntity);
                break;
            }
            case Kind::Repair: {
                auto* health = playerHealth();
                if (!health || scrap < run::Shop::RepairPrice || health->dead || health->current >= health->max) return;
                health->heal(health->max * run::Shop::RepairFraction);
                scrap -= run::Shop::RepairPrice;
                count(saves::counter::Repairs);
                count(saves::counter::ScrapSpent, run::Shop::RepairPrice);
                shopMessage = "Hull repaired";
                // on the ship, so a repair can glow on it
                drawing::triggerAction(*world, "shop_repair", player);
                break;
            }
            case Kind::Reroll: {
                const int price = shop.rerollPrice();
                if (shop.reroll(scrap, engine::core::random().engine())) {
                    shopMessage.clear();
                    count(saves::counter::Rerolls);
                    count(saves::counter::ScrapSpent, price);
                }
                break;
            }
            case Kind::Close:
                shopOpen = false;
                // what was bought is kept, should the run be left before the next wave ends
                saveRun();
                break;
        }
    }

    void SceneMain::runPendingAction() {
        switch (std::exchange(pendingAction, MenuAction::None)) {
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
            starfield.draw(pipeline.scene(), world->getCamera(), sky ? &*sky : nullptr, pipeline.time(), runSeed);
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
    }

    namespace {
        // a slot from Lua: { collection = "backpack" | "mount" | "turret", index, turret } (from 1)
        std::optional<inventory::SlotAddress> slotOf(const sol::object& value) {
            using inventory::SlotCollection;
            if (value.get_type() != sol::type::table) return std::nullopt;
            const auto table = value.as<sol::table>();
            const auto collection = table.get_or<std::string>("collection", "");
            const int index = table.get_or("index", 0);
            const int turret = table.get_or("turret", 0);
            if (index < 1) return std::nullopt;
            const auto at = static_cast<std::size_t>(index - 1);
            if (collection == "backpack") return inventory::SlotAddress{SlotCollection::SpellInventory, at};
            if (collection == "mount") return inventory::SlotAddress{SlotCollection::TurretMount, at};
            if (collection == "turret" && turret >= 1) {
                return inventory::SlotAddress{SlotCollection::TurretSpell, at, static_cast<std::size_t>(turret - 1)};
            }
            return std::nullopt;
        }

        std::string_view kindName(const screens::ItemKind kind) {
            switch (kind) {
                case screens::ItemKind::Projectile: return "projectile";
                case screens::ItemKind::Modifier: return "modifier";
                case screens::ItemKind::Multicast: return "multicast";
                case screens::ItemKind::Trigger: return "trigger";
                case screens::ItemKind::Utility: return "utility";
                case screens::ItemKind::Turret: break;
            }
            return "turret";
        }
    }

    void SceneMain::installRunApi() {
        auto run = sol::state_view(game.getScripts().state()).create_named_table("run");
        // the loadout: what is where, moved at once (drag and drop)
        run.set_function("move", [this](const sol::object& from, const sol::object& to) -> std::tuple<std::string, bool> {
            const auto source = slotOf(from);
            const auto destination = slotOf(to);
            if (!source || !destination || state != State::Playing) return {std::string(), false};
            const auto result = inventory.moveItem(*source, *destination);
            game.getUi().showMessage(result.message);
            return {result.message, result.action != inventory::MoveAction::Rejected};
        });
        run.set_function("can_move", [this](const sol::object& from, const sol::object& to) {
            const auto source = slotOf(from);
            const auto destination = slotOf(to);
            return source && destination && inventory.canMove(*source, *destination);
        });
        run.set_function("toggle_aim", [this](const int mount) {
            if (mount >= 1 && state == State::Playing) (void)inventory.toggleTurretTargetMode(static_cast<std::size_t>(mount - 1));
        });
        run.set_function("card", [this](const sol::object& slot, sol::this_state lua) -> sol::object {
            const auto address = slotOf(slot);
            if (!address) return sol::make_object(lua, sol::lua_nil);
            auto& ui = game.getUi();
            if (address->holdsSpell()) {
                if (const auto* spell = inventory.spellAt(*address)) {
                    return ui.itemCardModel(lua, inventory::describe(*spell), spell->getIcon(), nullptr);
                }
            } else if (const auto* turret = inventory.turretAt(address->index)) {
                return ui.itemCardModel(lua, inventory::describe(*turret), turret->getIcon(), turret);
            }
            return sol::make_object(lua, sol::lua_nil);
        });
        run.set_function("throw", [this](const sol::object& slot, const float x, const float y) {
            if (const auto address = slotOf(slot); address && inventory.hasItem(*address)) pendingThrows.push_back({*address, {x, y}});
        });
        run.set_function("buy", [this](const int offer) {
            if (offer >= 1) pendingShopAction = ShopAction{.kind = ShopAction::Kind::Buy, .offer = static_cast<std::size_t>(offer - 1)};
        });
        run.set_function("repair", [this] { pendingShopAction = ShopAction{.kind = ShopAction::Kind::Repair}; });
        run.set_function("reroll", [this] { pendingShopAction = ShopAction{.kind = ShopAction::Kind::Reroll}; });
        run.set_function("next_wave", [this] { pendingShopAction = ShopAction{.kind = ShopAction::Kind::Close}; });
        run.set_function("resume", [this] { pendingAction = MenuAction::Resume; });
        run.set_function("restart", [this] { pendingAction = MenuAction::Restart; });
        run.set_function("main_menu", [this] { pendingAction = MenuAction::MainMenu; });
    }

    void SceneMain::removeRunApi() { sol::state_view(game.getScripts().state())["run"] = sol::lua_nil; }

    bool SceneMain::keepShown(screens::Ui& ui, ui::graph::Stage::ViewId& view, const std::string_view name, const bool wanted) {
        if (wanted && view == 0) {
            view = ui.show(name);
        } else if (!wanted && view != 0) {
            ui.hide(view);
            view = 0;
        }
        return view != 0;
    }

    void SceneMain::drawPickupPrompt(screens::Ui& ui) {
        const inventory::Pickup* pickup = nullptr;
        const engine::ecs::Transform* transform = nullptr;
        if (state == State::Playing && !ui::Console::isOpen()) {
            if (const auto* reach = playerReach(); reach && reach->inReach) {
                auto& ecs = world->getECS();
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
        const void* item = pickup->spell ? static_cast<const void*>(pickup->spell.get()) : static_cast<const void*>(pickup->turret.get());
        if (item != promptItem) {
            promptItem = item;
            const sol::state_view lua(model.lua_state());
            if (pickup->spell) {
                model["card"] = ui.itemCardModel(lua, inventory::describe(*pickup->spell), pickup->spell->getIcon(), nullptr);
            } else if (pickup->turret) {
                model["card"] = ui.itemCardModel(lua, inventory::describe(*pickup->turret), pickup->turret->getIcon(), pickup->turret.get());
            } else {
                model["card"] = sol::lua_nil;
            }
        }
        const auto center = sf::Vector2f(game.getMainWindow().mapCoordsToPixel(transform->getPosition(), world->getCamera()));
        const bool room = pickup->spell    ? inventory.hasFreeSpellSlot()
                        : pickup->turret   ? inventory.hasFreeTurretMount()
                                           : true;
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

    void SceneMain::writeShop(screens::Ui& ui, const screens::HullReading& hull) {
        writeModel(ui.model(shopView), [&](const ui::graph::TableWriter& out) {
            out.integer("wave", shopWave);
            out.integer("scrap", scrap);
            const auto& offers = shop.getOffers();
            // as tall as its rows
            out.number("height", 220.0 + 48.0 * static_cast<double>(offers.size()));
            const auto list = out.table("offers");
            for (std::size_t i = 0; i < offers.size(); ++i) {
                const auto& [item, sold] = offers[i];
                const bool spell = item.kind == run::ShopItemKind::Spell;
                std::string kind = "Turret";
                const sf::Sprite* icon = nullptr;
                if (spell) {
                    if (const auto* found = catalog.findSpell(item.id)) {
                        kind = inventory::describe(*found).kind;
                        icon = found->getIcon();
                    }
                } else if (const auto* found = catalog.findTurret(item.id)) {
                    icon = found->getIcon();
                }
                std::string blocked;
                if (sold) blocked = "SOLD";
                else if (!(spell ? inventory.hasFreeSpellSlot() : inventory.hasFreeTurretMount())) blocked = spell ? "NO SLOT" : "NO MOUNT";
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
            out.text("message", shopMessage);
        });
    }

    void SceneMain::writeReport() {
        auto model = game.getUi().model(reportView);
        if (!model.valid()) return;
        sol::state_view lua(model.lua_state());
        model["pilot_name"] = reportPilot;
        model["file_number"] = screens::fileNumber(pilotId);
        if (reportPortrait.empty()) model["portrait"] = sol::lua_nil;
        else model["portrait"] = reportPortrait;
        auto numbers = lua.create_table();
        for (const auto& number : reportNumbers) numbers.add(numberTable(lua, number));
        model["numbers"] = numbers;
        auto kills = lua.create_table();
        for (const auto& tally : reportKills) kills.add(tallyTable(lua, tally));
        model["kills"] = kills;
        model["lost_to"] = tallyTable(lua, reportLostTo);
    }

    void SceneMain::writeLoadout(screens::Ui& ui) {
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

    void SceneMain::drawUI() {
        auto& ui = game.getUi();
        const bool playing = state == State::Playing;
        const bool shopShown = shopOpen && playing;
        const auto hull = playerHull();

        abilityReadings.clear();
        if (const auto* abilities = world->getECS().tryGetComponent<ship::Abilities>(player); abilities && hull.present && !hull.dead) {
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
        for (const auto& toast : toasts) news.push_back(toast.text);
        const auto& director = waves.getDirector();
        int wave = director.waveNumber();
        std::string waveNote;
        if (director.empty()) {
            waveNote = "no waves";
        } else if (shopOpen) {
            waveNote = "shop open";
        } else if (director.betweenWaves()) {
            wave += 1;
            waveNote = std::format("in {:.0f}s", std::ceil(director.pauseRemaining()));
        }
        // the HUD: the run's readings into its view's model (its controller and layout run
        // in the stage's pulse, at the end of the frame)
        ui.hudData({.hull = hull,
                    .stats = stats,
                    .inventory = inventory,
                    .abilities = abilityReadings,
                    .news = news,
                    .wave = wave,
                    .waveNote = waveNote,
                    .bestScore = bestScore,
                    .scrap = scrap,
                    .loadoutOpen = loadoutOpen && playing,
                    .loadoutRight = [&] {
                        const auto panel = loadoutView != 0 ? ui.nodeBounds(loadoutView, "panel") : std::nullopt;
                        return panel ? panel->position.x + panel->size.x : 0.f;
                    }()},
                   ui.model(hud));

        // the shop between waves (its controller asks for what is bought through `run`)
        if (keepShown(ui, shopView, "shop", shopShown)) writeShop(ui, hull);

        // TAB: every slot, drag and drop (its controller moves and throws through `run`)
        if (keepShown(ui, loadoutView, "loadout", loadoutOpen && playing)) writeLoadout(ui);

        // F1: the numbers, the chunk tags and the chunk map
        if (keepShown(ui, debugView, "debug", world->debugDraw)) debugOverlay.write(ui.model(debugView), *world, game.getMainWindow());
        // "Press E to pick up ..." over the item the ship is next to
        drawPickupPrompt(ui);

        (void)keepShown(ui, pauseView, "pause", state == State::Paused);
        // the ship was lost: the report, played out by its controller (it sounds its own
        // ticks and the stamp, and RESTART / MAIN MENU go through `run`)
        const bool reportWasShown = reportView != 0;
        if (keepShown(ui, reportView, "run_report", state == State::GameOver) && !reportWasShown) writeReport();
    }

    void SceneMain::dispatchWorldEvents() {
        world->getEventDispatcher().drainInto(game.getEvents());
    }
}
