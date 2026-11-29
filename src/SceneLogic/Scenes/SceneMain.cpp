//
// Created by iformat on 10/15/26.
//

#include "SceneMain.h"
#include "Game.h"
#include "Utility/UtiFuncs.h"
#include "Utility/Random.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <format>
#include <fstream>
#include <numbers>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

#include <boost/json.hpp>

#include "Components/BoundingBox.h"
#include "Components/CollisionShape.h"
#include "Components/Enemy.h"
#include "Components/EnemyWeapons.h"
#include "Components/Health.h"
#include "Components/Hitbox.h"
#include "Components/Projectile.h"
#include "Components/Pickup.h"
#include "Components/Player.h"
#include "Components/Rigidbody.h"
#include "Components/Transform.h"
#include "Components/TurretMountLayout.h"
#include "Events/EventSignalFactory.h"
#include "Systems/Behavior/BehaviorSystem.h"
#include "Systems/Enemy/EnemyWeaponSystem.h"
#include "Systems/Health/HealthSystem.h"
#include "Systems/Physics/CollisionSystem.h"
#include "Systems/Physics/CollisionResponseSystem.h"
#include "Systems/Physics/HitSystem.h"
#include "Systems/Physics/HitResponseSystem.h"
#include "Systems/Physics/MovementSystem.h"
#include "Systems/Projectiles/ProjectileSystem.h"
#include "Systems/Player/PlayerSystem.h"
#include "Systems/Player/TurretSystem.h"
#include "Systems/SpatialHashing/SpatialHash.h"
#include "Systems/Drawing/AnimationSystem.h"
#include "Systems/Drawing/Effects.h"
#include "Systems/Drawing/DrawingSystem.h"
#include "Utility/CustomEntityLoader.h"
#include "Utility/DataPath.h"
#include "Utility/Log.h"
#include "Utility/LuaCall.h"
#include "Utility/OffscreenIndicators.h"
#include "nuklear_config.h"

namespace ms::scene_logic::scenes {
    namespace {
        constexpr auto shipConfigPath = "assets/ships/player_ship.json";

        boost::json::object loadShipConfig() {
            std::ifstream configFile(utility::dataPath(shipConfigPath));
            if (!configFile) {
                throw std::runtime_error("Failed to open ship layout: " + std::string(shipConfigPath));
            }

            std::stringstream contents;
            contents << configFile.rdbuf();
            return boost::json::parse(contents.str()).as_object();
        }

        // a number from the ship file, or fallback when the key is missing
        float shipNumber(const boost::json::object& config, const char* key, const float fallback,
                         const bool mustBePositive) {
            const auto* value = config.if_contains(key);
            if (!value) return fallback;
            if (!value->is_number()) {
                throw std::runtime_error(std::string("'") + key + "' must be a number in " + shipConfigPath);
            }
            const auto number = static_cast<float>(value->to_number<double>());
            if (mustBePositive ? number <= 0.f : number < 0.f) {
                throw std::runtime_error(std::string("'") + key + "' must be " +
                                         (mustBePositive ? "greater than zero" : "zero or more") +
                                         " in " + shipConfigPath);
            }
            return number;
        }

        std::vector<sf::Vector2f> loadTurretMountOffsets(const boost::json::object& config) {
            const auto& mounts = config.at("turret_mounts").as_array();
            std::vector<sf::Vector2f> offsets;
            offsets.reserve(mounts.size());
            const auto coordinate = [](const boost::json::value& value) {
                return static_cast<float>(
                    value.is_double() ? value.as_double() : static_cast<double>(value.as_int64()));
            };
            for (const auto& mount : mounts) {
                const auto& object = mount.as_object();
                offsets.emplace_back(
                    coordinate(object.at("x")),
                    coordinate(object.at("y"))
                );
            }
            if (offsets.size() < inventory::DefaultTurretMountCount) {
                throw std::runtime_error("Ship layout must define at least one hardpoint per turret mount.");
            }
            return offsets;
        }

        constexpr auto waveFilePath = "assets/waves/default.json";
        // how far outside the visible rect enemies appear
        constexpr float spawnMargin = 64.f;
        constexpr float formationSpacing = 48.f;
        constexpr int formationColumns = 6;

        // used when the wave file can't be read: one endless ring wave of the first enemy
        WavePlan fallbackWavePlan(const std::string& enemy) {
            WavePlan plan;
            plan.waves.push_back(Wave{
                .entries = {WaveEntry{.enemy = enemy, .count = 8, .delay = 0.f, .interval = 0.5f,
                                      .spawn = SpawnPattern::Ring}},
                .pause = 2.f
            });
            return plan;
        }

        std::string formatTime(const float seconds) {
            const int total = static_cast<int>(seconds);
            return std::format("{}:{:02}", total / 60, total % 60);
        }

        // a button with the menus' nine-slice look
        bool styledButton(nk_context* ctx, const nk_style_button& style, const char* text) {
            nk_style_push_style_item(ctx, &ctx->style.button.normal, style.normal);
            nk_style_push_style_item(ctx, &ctx->style.button.hover, style.hover);
            nk_style_push_style_item(ctx, &ctx->style.button.active, style.active);
            nk_style_push_float(ctx, &ctx->style.button.border, 0.f);
            const bool clicked = nk_button_label(ctx, text);
            nk_style_pop_float(ctx);
            nk_style_pop_style_item(ctx);
            nk_style_pop_style_item(ctx);
            nk_style_pop_style_item(ctx);
            return clicked;
        }
    }

    SceneMain::SceneMain(Game& game, std::string name) : SceneBase(game, std::move(name)) {
        world->registerSystem<systems::PlayerSystem>();
        world->registerSystem<systems::ProjectileSystem>();
        world->registerSystem<systems::MovementSystem>();
        behaviorSystem = &world->registerSystem<systems::BehaviorSystem>();
        world->registerSystem<systems::SpatialHash>();
        collisionSystem = &world->registerSystem<systems::CollisionSystem>();
        auto& collisionResponse = world->registerSystem<systems::CollisionResponseSystem>();
        collisionSystem->setCollisionResponseSystem(&collisionResponse);
        world->registerSystem<systems::HitSystem>();
        world->registerSystem<systems::HitResponseSystem>(game.getEventHandler());
        world->registerSystem<systems::HealthSystem>();
        world->registerSystem<systems::TurretSystem>(inventory);
        world->registerSystem<systems::EnemyWeaponSystem>();
        animationSystem = &world->registerSystem<systems::AnimationSystem>();
        world->registerSystem<systems::DrawingSystem>();

        ui.root = std::make_unique<ui::UINode>();

        inventory.buildUI(*ui.root);
        utility::CustomEntityLoader loader{this->game};
        std::vector<ShopItem> shopItems;
        for (auto& definition : loader.loadSpells()) {
            spellsById.emplace(definition.id, definition.spell);
            if (definition.enemyOnly) continue;
            shopItems.push_back({ShopItemKind::Spell, definition.id, definition.spell.getName(), definition.price});
            if (!inventory.storeSpell(std::move(definition.spell))) {
                logging::warn("Spell inventory is full; '{}' was not added", definition.id);
            }
        }
        std::size_t turretIndex = 0;
        for (auto& definition : loader.loadTurrets()) {
            // every turret, loaded with its spells, can be handed to enemies
            inventory::Turret armed = definition.turret;
            for (std::size_t slot = 0; slot < definition.spells.size(); ++slot) {
                if (const auto spell = spellsById.find(definition.spells[slot]); spell != spellsById.end()) {
                    armed.setSpell(slot, spell->second);
                }
            }
            enemyTurrets.insert_or_assign(definition.id, std::move(armed));

            if (definition.enemyOnly) continue;
            shopItems.push_back({ShopItemKind::Turret, definition.id, definition.turret.getName(), definition.price});
            if (turretIndex >= inventory.turretMountCount()) {
                logging::warn("More turrets than player mounts; '{}' and later turrets are not mounted",
                              definition.id);
                break;
            }
            if (!inventory.setTurret(turretIndex, std::move(definition.turret))) {
                logging::warn("Failed to mount turret '{}'", definition.id);
                continue;
            }
            for (std::size_t slot = 0; slot < definition.spells.size(); ++slot) {
                const auto spell = spellsById.find(definition.spells[slot]);
                if (spell == spellsById.end()) {
                    logging::warn("Turret '{}' references unknown spell '{}'", definition.id,
                                  definition.spells[slot]);
                    continue;
                }
                if (slot >= inventory.turretSpellSlotCount(turretIndex) ||
                    !inventory.setSpell({inventory::SlotCollection::TurretSpell, slot, turretIndex},
                                        spell->second)) {
                    logging::warn("Turret '{}' does not have enough spell slots for its deck", definition.id);
                    break;
                }
            }
            ++turretIndex;
        }
        enemyDefinitions = loader.loadEnemies();
        shop.setCatalog(std::move(shopItems));
        startingLoadout = inventory.saveLoadout();
    }

    void SceneMain::init() {
        // every run starts from an empty world, whatever the last run left behind
        world->clear();
        simulationAccumulator = 0.f;
        state = GameState::Playing;
        pendingAction = PendingAction::None;
        stats = {};
        newBestScore = false;
        announcedWave = 0;
        warnedInventoryFull = false;
        spawnRequests.clear();
        // every run gets its own seed, logged so the run can be played again (L12)
        const std::uint64_t fixedSeed = game.getSettings()->gameplay.seed;
        const std::uint64_t seed = fixedSeed != 0 ? fixedSeed : utility::Random::freshSeed();
        utility::random().reseed(seed);
        logging::info("Run seed {}{}", seed, fixedSeed != 0 ? " (fixed in settings.json)" : "");
        inventory.restoreLoadout(startingLoadout);
        inventory.setPointerBlocker(std::nullopt);
        scrap = 0;
        shopOpen = false;
        shopWave = 0;
        shopMessage.clear();
        pendingShopAction.reset();
        loadBestScore();

        auto& events = game.getEventHandler();
        connections.push_back(utility::EventSignalFactory::createEventSignal<Event::RemoveEntity>(
            events,
            [this](Event::RemoveEntity const& e) { world->getECS().destroyEntity(e.entity); }));
        connections.push_back(utility::EventSignalFactory::createEventSignal<Event::EntityDied>(
            events,
            [this](Event::EntityDied const& e) {
                // the entity is removed by a RemoveEntity queued after this event,
                // so its components can still be read here
                auto& ecs = world->getECS();
                if (!ecs.isEntityAlive(e.entity)) return;
                // copy what's needed first: spawning drops and effects adds components
                std::optional<sf::Vector2f> position;
                if (const auto* transform = ecs.tryGetComponent<components::Transform>(e.entity)) {
                    position = transform->getPosition();
                }
                std::string deathSound = "explosion";
                float deathVolume = 1.f;
                if (const auto* enemy = ecs.tryGetComponent<components::Enemy>(e.entity)) {
                    const auto* definition = findEnemyDefinition(enemy->definitionId);
                    if (definition) deathSound = definition->deathSound;
                    deathVolume = 0.6f;
                    onEnemyKilled(e.entity, definition, position);
                }
                if (position) systems::spawnEffect(*world, "Explosion", *position, 2.5f);
                if (!deathSound.empty()) systems::playSound(*world, deathSound, deathVolume);
            }));
        connections.push_back(utility::EventSignalFactory::createEventSignal<Event::PlayerDied>(
            events,
            [this](Event::PlayerDied const&) { enterGameOver(); }));
        connections.push_back(utility::EventSignalFactory::createEventSignal<sf::Event::KeyPressed>(
            events,
            [this](sf::Event::KeyPressed const& key) {
                if (key.code == sf::Keyboard::Key::F1) world->debugDraw = !world->debugDraw;
                if (key.code == sf::Keyboard::Key::Escape) {
                    if (state == GameState::Playing) setPaused(true);
                    else if (state == GameState::Paused) setPaused(false);
                }
            }));
        createPlayer();
        // start centred on the ship so enemies spawn around it and the first frame
        // doesn't swoop in from the old view
        updateCamera(0.f, true);

        if (enemyDefinitions.empty()) {
            logging::warn("No enemy definitions loaded; the main scene starts without enemies");
            waves.reset({});
            return;
        }
        // the file is read on every run, so wave edits show up on Restart
        try {
            waves.reset(loadWavePlan(utility::dataPath(waveFilePath)));
            if (waves.empty()) logging::warn("{} has no waves", waveFilePath);
        } catch (const std::exception& error) {
            logging::error("{}; using a single endless wave instead", error.what());
            waves.reset(fallbackWavePlan(enemyDefinitions.front().id));
        }
    }

    void SceneMain::destroy() {
        for (auto& connection : connections) connection.disconnect();
        connections.clear();
        world->clear();
        playerEntity.reset();
        spawnRequests.clear();
        pendingAction = PendingAction::None;
        pendingShopAction.reset();
        shopOpen = false;
        inventory.setPointerBlocker(std::nullopt);
        // other scenes draw with the plain window view
        // (sized to the current window, so menus aren't stretched after a resize)
        auto& window = game.getMainWindow();
        window.setView(sf::View(sf::FloatRect({0.f, 0.f}, sf::Vector2f(window.getSize()))));
    }

    void SceneMain::updateCamera(const float elapsedTime, const bool snap) {
        auto& ecs = world->getECS();
        auto& camera = world->getCamera();
        // one world unit per pixel, so resizing shows more of the world instead of stretching it
        const auto windowSize = game.getMainWindow().getSize();
        camera.setSize({static_cast<float>(windowSize.x), static_cast<float>(windowSize.y)});

        if (!playerEntity || !ecs.isEntityAlive(*playerEntity) ||
            !ecs.hasComponent<components::Transform>(*playerEntity)) {
            return; // no ship: the camera stays where it last was
        }

        // fraction of the remaining distance closed per second; higher = tighter follow
        constexpr float followRate = 8.f;
        const auto target = ecs.getComponent<components::Transform>(*playerEntity).getPosition();
        const float blend = snap ? 1.f : std::min(1.f, followRate * elapsedTime);
        camera.setCenter(camera.getCenter() + (target - camera.getCenter()) * blend);
    }

    void SceneMain::update(float elapsedTime) {
        constexpr float fixedTimeStep = 1.f / 60.f;
        constexpr float maximumFrameTime = 0.25f;

        runPendingAction();
        // "Main menu" switched scenes: this scene is torn down, draw nothing more
        if (game.getSceneManager().getCurrentScene() != this) return;
        runShopAction();
        averageFrameTime += (elapsedTime - averageFrameTime) * 0.05f;

        if (state == GameState::Playing) {
            simulationAccumulator += std::min(elapsedTime, maximumFrameTime);
            while (simulationAccumulator >= fixedTimeStep) {
                step(fixedTimeStep);
                simulationAccumulator -= fixedTimeStep;
                // the ship died (or Escape was pressed) during this step: stop here
                if (state != GameState::Playing) {
                    simulationAccumulator = 0.f;
                    break;
                }
            }
        } else if (state == GameState::GameOver) {
            // the world is frozen, but explosions still play out and clean up after themselves
            simulationAccumulator += std::min(elapsedTime, maximumFrameTime);
            while (simulationAccumulator >= fixedTimeStep) {
                animationSystem->update(fixedTimeStep);
                dispatchWorldEvents();
                simulationAccumulator -= fixedTimeStep;
            }
        }

        // paused and game over keep drawing the frozen world, so the wreck stays on screen
        updateCamera(elapsedTime, false);
        auto& window = game.getMainWindow();
        window.setView(world->getCamera());
        starfield.draw(window, world->getCamera());
        if (world->debugDraw) world->getQuadtree().draw(window);
        world->getECS().render();
        drawEnemyIndicators();

        dispatchWorldEvents();
    }

    void SceneMain::drawEnemyIndicators() {
        indicatorPositions.clear();
        world->getECS().view<components::Enemy, components::Transform>().each(
            [this](const ecs::Entity, const components::Enemy&, const components::Transform& transform) {
                indicatorPositions.push_back(transform.getPosition());
            });
        utility::drawOffscreenIndicators(game.getMainWindow(), world->getCamera(), indicatorPositions);
    }

    void SceneMain::step(const float deltaTime) {
        const auto stepStart = std::chrono::steady_clock::now();
        world->getECS().update(deltaTime);
        const std::chrono::duration<float> stepTime = std::chrono::steady_clock::now() - stepStart;
        averageStepTime += (stepTime.count() - averageStepTime) * 0.05f;
        averageBehaviorTime += (behaviorSystem->lastUpdateSeconds - averageBehaviorTime) * 0.05f;
        averageCollisionTime += (collisionSystem->lastUpdateSeconds - averageCollisionTime) * 0.05f;
        // hits, deaths and removals from this step are handled before the next
        // step, so a destroyed projectile can't hit again in the same frame
        dispatchWorldEvents();
        if (state != GameState::Playing) return;

        stats.timeSurvived += deltaTime;
        std::size_t enemiesAlive = 0;
        world->getECS().view<components::Enemy>().each(
            [&enemiesAlive](const ecs::Entity, const components::Enemy&) { ++enemiesAlive; });
        // a cleared wave opens the shop; the next wave waits until it is closed
        if (!shopOpen && !shop.empty() && waves.betweenWaves() && waves.waveNumber() > shopWave) {
            openShop();
        }
        if (!shopOpen) waves.update(deltaTime, enemiesAlive, spawnRequests);
        if (waves.waveNumber() != announcedWave) {
            announcedWave = waves.waveNumber();
            systems::playSound(*world, "wave", 0.7f);
        }
        spawnWaveEnemies();
        updatePickups(deltaTime);
    }

    const utility::CustomEnemyDefinition* SceneMain::findEnemyDefinition(const std::string& id) const {
        const auto it = std::ranges::find_if(enemyDefinitions, [&id](auto const& d) { return d.id == id; });
        if (it != enemyDefinitions.end()) return &*it;
        if (enemyDefinitions.empty()) return nullptr;
        if (scripting::firstFailure("wave enemy " + id)) {
            logging::warn("Waves ask for unknown enemy '{}'; spawning '{}' instead", id,
                          enemyDefinitions.front().id);
        }
        return &enemyDefinitions.front();
    }

    void SceneMain::spawnWaveEnemies() {
        for (const auto& request : spawnRequests) {
            const auto* definition = findEnemyDefinition(request.enemy);
            if (!definition) break;
            try {
                createEnemy(*definition, spawnPosition(request), request.healthScale);
            } catch (const std::exception& error) {
                if (scripting::firstFailure("spawn " + definition->id)) {
                    logging::error("Failed to spawn enemy '{}': {}", definition->id, error.what());
                }
            }
        }
        spawnRequests.clear();
    }

    sf::Vector2f SceneMain::spawnPosition(const SpawnRequest& request) {
        const auto& camera = world->getCamera();
        const sf::Vector2f center = camera.getCenter();
        // half the visible rect plus the margin: anything on this rect is just off screen
        const sf::Vector2f half = camera.getSize() / 2.f + sf::Vector2f(spawnMargin, spawnMargin);
        std::uniform_real_distribution<float> unit(0.f, 1.f);

        // outward direction and the direction along each side (top, right, bottom, left)
        constexpr std::array<sf::Vector2f, 4> outward{{{0.f, -1.f}, {1.f, 0.f}, {0.f, 1.f}, {-1.f, 0.f}}};
        constexpr std::array<sf::Vector2f, 4> along{{{1.f, 0.f}, {0.f, 1.f}, {1.f, 0.f}, {0.f, 1.f}}};
        const auto side = static_cast<std::size_t>(request.side & 3);
        const float sideDistance = side % 2 == 0 ? half.y : half.x;   // centre to this side
        const float sideLength = side % 2 == 0 ? half.x : half.y;     // half the side's length

        switch (request.pattern) {
            case SpawnPattern::Ring: {
                const float angle = unit(utility::random().engine()) * 2.f * std::numbers::pi_v<float>;
                const sf::Vector2f direction(std::cos(angle), std::sin(angle));
                // stretch the direction until it meets the rect around the view
                const float tx = direction.x != 0.f ? half.x / std::abs(direction.x) : INFINITY;
                const float ty = direction.y != 0.f ? half.y / std::abs(direction.y) : INFINITY;
                return center + direction * std::min(tx, ty);
            }
            case SpawnPattern::Edge: {
                const float offset = (unit(utility::random().engine()) * 2.f - 1.f) * sideLength;
                return center + outward[side] * sideDistance + along[side] * offset;
            }
            case SpawnPattern::Formation: {
                const int columns = std::min(formationColumns, std::max(1, request.groupSize));
                const int column = request.index % columns;
                const int row = request.index / columns;
                const float offset = (static_cast<float>(column) - static_cast<float>(columns - 1) / 2.f) *
                                     formationSpacing;
                const float depth = sideDistance + static_cast<float>(row) * formationSpacing;
                return center + outward[side] * depth + along[side] * offset;
            }
        }
        return center + sf::Vector2f(half.x, 0.f);
    }

    void SceneMain::onEnemyKilled(const ecs::Entity enemy, const utility::CustomEnemyDefinition* definition,
                                  const std::optional<sf::Vector2f> position) {
        if (state == GameState::GameOver) return;
        stats.score += world->getECS().getComponent<components::Enemy>(enemy).scoreValue;
        ++stats.kills;
        if (definition && position && definition->scrap > 0) spawnScrap(definition->scrap, *position);

        if (!definition || !position || definition->loot.empty() || definition->dropChance <= 0.f) return;
        std::uniform_real_distribution<float> roll(0.f, 1.f);
        if (roll(utility::random().engine()) >= definition->dropChance) return;
        std::uniform_int_distribution<std::size_t> pick(0, definition->loot.size() - 1);
        spawnPickup(definition->loot[pick(utility::random().engine())], *position);
    }

    void SceneMain::spawnPickup(const std::string& spellId, const sf::Vector2f position) {
        const auto spell = spellsById.find(spellId);
        if (spell == spellsById.end()) {
            if (scripting::firstFailure("loot " + spellId)) {
                logging::warn("Loot names unknown spell '{}'", spellId);
            }
            return;
        }
        const sf::Sprite* icon = spell->second.getIcon();
        auto& ecs = world->getECS();
        const auto entity = ecs.createEntity();
        auto& transform = ecs.addComponent<components::Transform>(entity);
        transform.setPosition(position);
        transform.setScale({2.f, 2.f});
        if (icon) {
            components::Drawable drawable;
            drawable.sprite.emplace(icon->getTexture(), icon->getTextureRect(), 1, std::nullopt);
            ecs.addComponent<components::Drawable>(entity, std::move(drawable));
        }
        ecs.addComponent<components::Pickup>(entity, components::Pickup{.spellId = spellId});
    }

    void SceneMain::spawnScrap(const int value, const sf::Vector2f position) {
        auto& ecs = world->getECS();
        const auto entity = ecs.createEntity();
        auto& transform = ecs.addComponent<components::Transform>(entity);
        // a little off the wreck, so it doesn't sit under a dropped spell
        std::uniform_real_distribution<float> offset(-12.f, 12.f);
        transform.setPosition(position + sf::Vector2f(offset(utility::random().engine()), offset(utility::random().engine())));

        // a gold diamond, a bit bigger for more scrap
        const float radius = 5.f + std::min(static_cast<float>(value), 20.f) * 0.3f;
        sf::VertexArray diamond(sf::PrimitiveType::TriangleFan, 4);
        diamond[0].position = {0.f, -radius};
        diamond[1].position = {radius * 0.7f, 0.f};
        diamond[2].position = {0.f, radius};
        diamond[3].position = {-radius * 0.7f, 0.f};
        for (std::size_t i = 0; i < 4; ++i) diamond[i].color = sf::Color(255, 205, 70);
        components::Drawable drawable;
        drawable.vertices = std::move(diamond);
        ecs.addComponent<components::Drawable>(entity, std::move(drawable));
        ecs.addComponent<components::Pickup>(entity, components::Pickup{.scrap = value});
    }

    void SceneMain::updatePickups(const float deltaTime) {
        auto& ecs = world->getECS();
        std::optional<sf::Vector2f> shipPosition;
        if (playerEntity) {
            const auto* health = ecs.tryGetComponent<components::Health>(*playerEntity);
            const auto* transform = ecs.tryGetComponent<components::Transform>(*playerEntity);
            if (transform && !(health && health->dead)) shipPosition = transform->getPosition();
        }

        constexpr float pickupRadius = 30.f;
        constexpr float blinkTime = 3.f; // pickups blink for this long before they vanish
        constexpr float magnetRadius = 180.f;
        constexpr float magnetSpeed = 420.f; // px/s
        std::vector<ecs::Entity> touched;
        ecs.view<components::Pickup, components::Transform>().each(
            [&](const ecs::Entity entity, components::Pickup& pickup, components::Transform& transform) {
                if (pickup.taken) return;
                pickup.lifeLeft -= deltaTime;
                transform.rotate(sf::degrees(90.f * deltaTime));
                if (auto* drawable = ecs.tryGetComponent<components::Drawable>(entity)) {
                    const bool dim = pickup.lifeLeft < blinkTime && static_cast<int>(pickup.lifeLeft * 6.f) % 2 == 1;
                    const std::uint8_t alpha = dim ? 70 : 255;
                    if (drawable->sprite) drawable->sprite->sprite.setColor(sf::Color(255, 255, 255, alpha));
                    if (drawable->vertices) {
                        for (std::size_t i = 0; i < drawable->vertices->getVertexCount(); ++i) {
                            (*drawable->vertices)[i].color.a = alpha;
                        }
                    }
                }
                if (pickup.lifeLeft <= 0.f) {
                    pickup.taken = true;
                    world->getEventDispatcher().push(Event::RemoveEntity(entity));
                    return;
                }
                if (!shipPosition) return;
                const sf::Vector2f toShip = *shipPosition - transform.getPosition();
                const float distanceSquared = toShip.lengthSquared();
                if (distanceSquared <= pickupRadius * pickupRadius) {
                    touched.push_back(entity);
                } else if (pickup.scrap > 0 && distanceSquared <= magnetRadius * magnetRadius) {
                    // scrap drifts to a ship that comes close
                    const float distance = std::sqrt(distanceSquared);
                    transform.move(toShip / distance * std::min(distance, magnetSpeed * deltaTime));
                }
            });

        for (const auto entity : touched) {
            auto* pickup = ecs.tryGetComponent<components::Pickup>(entity);
            if (!pickup || pickup->taken) continue;
            if (pickup->scrap > 0) {
                scrap += pickup->scrap;
                pickup->taken = true;
                world->getEventDispatcher().push(Event::RemoveEntity(entity));
                systems::playSound(*world, "pickup", 0.35f);
                continue;
            }
            const auto spell = spellsById.find(pickup->spellId);
            if (spell == spellsById.end()) continue;
            if (!inventory.storeSpell(spell->second)) {
                // stays where it is until there's room (or it times out)
                if (!warnedInventoryFull) {
                    logging::info("Spell inventory is full; make room to pick up '{}'", spell->second.getName());
                    warnedInventoryFull = true;
                }
                continue;
            }
            pickup->taken = true;
            world->getEventDispatcher().push(Event::RemoveEntity(entity));
            systems::playSound(*world, "pickup", 0.8f);
            logging::info("Picked up {}", spell->second.getName());
        }
    }

    void SceneMain::enterGameOver() {
        if (state == GameState::GameOver) return;
        state = GameState::GameOver;
        simulationAccumulator = 0.f;
        logging::info("Player ship destroyed: score {}, {} kills, survived {}, wave {}",
                      stats.score, stats.kills, formatTime(stats.timeSurvived), waves.waveNumber());
        if (stats.score > bestScore) {
            bestScore = stats.score;
            newBestScore = true;
            saveBestScore();
        }
    }

    void SceneMain::setPaused(const bool paused) {
        if (paused && state == GameState::Playing) {
            state = GameState::Paused;
        } else if (!paused && state == GameState::Paused) {
            state = GameState::Playing;
            // don't make up for the paused time with a burst of steps
            simulationAccumulator = 0.f;
        }
    }

    void SceneMain::openShop() {
        shopOpen = true;
        shopWave = waves.waveNumber();
        shop.open(utility::random().engine());
        shopMessage.clear();
        systems::playSound(*world, "pickup", 0.8f);
        logging::info("Wave {} cleared; shop open with {} scrap", shopWave, scrap);
    }

    void SceneMain::runShopAction() {
        if (!pendingShopAction) return;
        const auto action = *std::exchange(pendingShopAction, std::nullopt);
        if (!shopOpen || state != GameState::Playing) return;

        switch (action.kind) {
            case ShopAction::Kind::Buy: {
                if (!shop.canBuy(action.offer, scrap)) return;
                const auto& item = shop.getOffers()[action.offer].item;
                bool delivered = false;
                if (item.kind == ShopItemKind::Spell) {
                    if (const auto spell = spellsById.find(item.id); spell != spellsById.end()) {
                        delivered = inventory.storeSpell(spell->second).has_value();
                    }
                } else if (const auto turret = enemyTurrets.find(item.id); turret != enemyTurrets.end()) {
                    // comes with its usual spells loaded
                    delivered = inventory.storeTurret(turret->second).has_value();
                }
                if (!delivered) {
                    shopMessage = "No room for " + item.name;
                    return;
                }
                shopMessage = "Bought " + item.name;
                logging::info("Bought {} for {} scrap", item.name, item.price);
                shop.buy(action.offer, scrap);
                systems::playSound(*world, "pickup", 0.8f);
                break;
            }
            case ShopAction::Kind::Repair: {
                if (!playerEntity || scrap < Shop::RepairPrice) return;
                auto* health = world->getECS().tryGetComponent<components::Health>(*playerEntity);
                if (!health || health->dead || health->current >= health->max) return;
                health->current = std::min(health->max, health->current + health->max * Shop::RepairFraction);
                scrap -= Shop::RepairPrice;
                shopMessage = "Hull repaired";
                systems::playSound(*world, "pickup", 0.8f);
                break;
            }
            case ShopAction::Kind::Reroll:
                if (shop.reroll(scrap, utility::random().engine())) shopMessage.clear();
                break;
            case ShopAction::Kind::Close:
                shopOpen = false;
                inventory.setPointerBlocker(std::nullopt);
                break;
        }
    }

    void SceneMain::runPendingAction() {
        const auto action = std::exchange(pendingAction, PendingAction::None);
        switch (action) {
            case PendingAction::None:
                break;
            case PendingAction::Resume:
                setPaused(false);
                break;
            case PendingAction::Restart:
                destroy();
                init();
                break;
            case PendingAction::MainMenu:
                game.getSceneManager().changeScene("main_menu");
                break;
        }
    }

    void SceneMain::loadBestScore() {
        bestScore = 0;
        const auto& saves = game.getSaveDirs().saves;
        if (saves.empty()) return;
        const auto path = saves / "best_score.json";
        std::ifstream file(path);
        if (!file) return; // no best score yet
        try {
            std::stringstream contents;
            contents << file.rdbuf();
            const auto json = boost::json::parse(contents.str()).as_object();
            bestScore = static_cast<int>(json.at("best_score").to_number<std::int64_t>());
        } catch (const std::exception& error) {
            logging::warn("Could not read {}: {}", path.string(), error.what());
        }
    }

    void SceneMain::saveBestScore() const {
        const auto& saves = game.getSaveDirs().saves;
        if (saves.empty()) return;
        const auto path = saves / "best_score.json";
        std::ofstream file(path, std::ios::trunc);
        if (!file) {
            logging::warn("Could not write {}", path.string());
            return;
        }
        file << boost::json::serialize(boost::json::object{{"best_score", bestScore}}) << '\n';
    }

    void SceneMain::drawUI(nk_context* ctx) {
        SceneBase::drawUI(ctx); // the inventory
        drawHud(ctx);
        if (world->debugDraw) drawDebugOverlay(ctx);
        const bool shopVisible = shopOpen && state == GameState::Playing;
        if (shopVisible) drawShopPanel(ctx);
        else inventory.setPointerBlocker(std::nullopt);
        if (state != GameState::Playing) drawMenuPanel(ctx);
    }

    void SceneMain::drawDebugOverlay(nk_context* ctx) const {
        auto& ecs = world->getECS();
        std::size_t projectiles = 0;
        ecs.view<components::Projectile>().each(
            [&projectiles](const ecs::Entity, const components::Projectile&) { ++projectiles; });
        std::size_t enemies = 0;
        ecs.view<components::Enemy>().each(
            [&enemies](const ecs::Entity, const components::Enemy&) { ++enemies; });

        const std::string lines[] = {
            std::format("Frame  {:.2f} ms ({:.0f} fps)", averageFrameTime * 1000.f,
                        averageFrameTime > 0.f ? 1.f / averageFrameTime : 0.f),
            std::format("Step   {:.2f} ms", averageStepTime * 1000.f),
            std::format("  AI   {:.2f} ms", averageBehaviorTime * 1000.f),
            std::format("  Coll {:.2f} ms", averageCollisionTime * 1000.f),
            std::format("Tri pairs   {} ({})", collisionSystem->lastTrianglePairs,
                        collisionSystem->lastUsedGpu ? "GPU" : "CPU"),
            std::format("Entities    {}", ecs.getAliveCount()),
            std::format("Enemies     {}", enemies),
            std::format("Projectiles {}", projectiles),
            std::format("Quadtree    {} nodes", world->getQuadtree().nodeCount()),
            std::format("Errors      {}", logging::errorCount()),
        };
        constexpr float lineHeight = 16.f;
        // each row also takes the window's row spacing, plus padding above and below
        const auto& window = ctx->style.window;
        const float height = static_cast<float>(std::size(lines)) * (lineHeight + window.spacing.y) +
                             window.padding.y * 2.f + 4.f;
        const struct nk_rect bounds{12.f, 150.f, 230.f, height};
        nk_style_push_style_item(ctx, &ctx->style.window.fixed_background,
                                 nk_style_item_color(nk_rgba(0, 0, 0, 150)));
        nk_window_set_bounds(ctx, "DebugOverlay", bounds);
        if (nk_begin(ctx, "DebugOverlay", bounds, NK_WINDOW_NO_INPUT | NK_WINDOW_NO_SCROLLBAR)) {
            nk_layout_row_dynamic(ctx, lineHeight, 1);
            for (const auto& line : lines) nk_label(ctx, line.c_str(), NK_TEXT_LEFT);
        }
        nk_end(ctx);
        nk_style_pop_style_item(ctx);
    }

    void SceneMain::drawHud(nk_context* ctx) const {
        constexpr float width = 300.f;
        constexpr float height = 74.f;
        // bottom centre, above the inventory's status line
        constexpr float bottomGap = 40.f;
        const auto windowSize = game.getMainWindow().getSize();
        const struct nk_rect bounds{
            (static_cast<float>(windowSize.x) - width) / 2.f,
            static_cast<float>(windowSize.y) - height - bottomGap,
            width, height
        };

        float healthFraction = 0.f;
        nk_size current = 0;
        nk_size maximum = 1;
        if (playerEntity) {
            if (const auto* health = world->getECS().tryGetComponent<components::Health>(*playerEntity)) {
                current = static_cast<nk_size>(std::ceil(health->current));
                maximum = std::max<nk_size>(1, static_cast<nk_size>(std::ceil(health->max)));
                healthFraction = health->max > 0.f ? health->current / health->max : 0.f;
            }
        }
        const struct nk_color barColor = healthFraction > 0.5f ? nk_rgb(70, 200, 90)
                                : healthFraction > 0.25f ? nk_rgb(230, 190, 60)
                                : nk_rgb(220, 60, 60);

        nk_style_push_style_item(ctx, &ctx->style.window.fixed_background,
                                 nk_style_item_color(nk_rgba(0, 0, 0, 110)));
        nk_style_push_style_item(ctx, &ctx->style.progress.cursor_normal, nk_style_item_color(barColor));
        nk_window_set_bounds(ctx, "HUD", bounds);
        if (nk_begin(ctx, "HUD", bounds, NK_WINDOW_NO_INPUT | NK_WINDOW_NO_SCROLLBAR)) {
            nk_layout_row_begin(ctx, NK_DYNAMIC, 18.f, 3);
            nk_layout_row_push(ctx, 0.2f);
            nk_label(ctx, "HULL", NK_TEXT_LEFT);
            nk_layout_row_push(ctx, 0.55f);
            nk_prog(ctx, current, maximum, nk_false);
            nk_layout_row_push(ctx, 0.25f);
            nk_label(ctx, std::format("{}/{}", current, maximum).c_str(), NK_TEXT_RIGHT);
            nk_layout_row_end(ctx);

            nk_layout_row_dynamic(ctx, 18.f, 3);
            nk_label(ctx, std::format("Score {}", stats.score).c_str(), NK_TEXT_LEFT);
            nk_label(ctx, std::format("Kills {}", stats.kills).c_str(), NK_TEXT_CENTERED);
            nk_label(ctx, std::format("Best {}", bestScore).c_str(), NK_TEXT_RIGHT);

            nk_layout_row_dynamic(ctx, 18.f, 3);
            std::string waveText;
            if (waves.empty()) waveText = "No waves";
            else if (shopOpen) waveText = "Shop open";
            else if (waves.betweenWaves()) {
                waveText = std::format("Wave {} in {:.0f}s", waves.waveNumber() + 1,
                                       std::ceil(waves.pauseRemaining()));
            } else waveText = std::format("Wave {}", waves.waveNumber());
            nk_label(ctx, waveText.c_str(), NK_TEXT_LEFT);
            nk_label(ctx, std::format("Scrap {}", scrap).c_str(), NK_TEXT_CENTERED);
            nk_label(ctx, formatTime(stats.timeSurvived).c_str(), NK_TEXT_RIGHT);
        }
        nk_end(ctx);
        nk_style_pop_style_item(ctx);
        nk_style_pop_style_item(ctx);
    }

    void SceneMain::drawMenuPanel(nk_context* ctx) {
        constexpr auto name = "RunMenu";
        constexpr float width = 260.f;
        const bool gameOver = state == GameState::GameOver;
        const float height = gameOver ? 290.f : 220.f;
        const auto windowSize = game.getMainWindow().getSize();
        const struct nk_rect bounds{
            (static_cast<float>(windowSize.x) - width) / 2.f,
            (static_cast<float>(windowSize.y) - height) / 2.f,
            width, height
        };

        const auto buttonStyle = ui::nineSliceButtonStyle(game.getAssetManager().textureMap.at("red_button"));
        const auto button = [ctx, &buttonStyle](const char* text) { return styledButton(ctx, buttonStyle, text); };

        nk_style_push_style_item(ctx, &ctx->style.window.fixed_background,
                                 nk_style_item_color(nk_rgba(12, 16, 24, 225)));
        nk_window_set_bounds(ctx, name, bounds);
        if (nk_begin(ctx, name, bounds, NK_WINDOW_BORDER | NK_WINDOW_NO_SCROLLBAR)) {
            nk_layout_row_dynamic(ctx, 30.f, 1);
            nk_label(ctx, gameOver ? "GAME OVER" : "PAUSED", NK_TEXT_CENTERED);

            if (gameOver) {
                nk_layout_row_dynamic(ctx, 18.f, 2);
                nk_label(ctx, "Score", NK_TEXT_LEFT);
                nk_label(ctx, std::to_string(stats.score).c_str(), NK_TEXT_RIGHT);
                nk_label(ctx, "Kills", NK_TEXT_LEFT);
                nk_label(ctx, std::to_string(stats.kills).c_str(), NK_TEXT_RIGHT);
                nk_label(ctx, "Time survived", NK_TEXT_LEFT);
                nk_label(ctx, formatTime(stats.timeSurvived).c_str(), NK_TEXT_RIGHT);
                nk_label(ctx, "Wave", NK_TEXT_LEFT);
                nk_label(ctx, std::to_string(waves.waveNumber()).c_str(), NK_TEXT_RIGHT);
                nk_layout_row_dynamic(ctx, 18.f, 1);
                nk_label(ctx, newBestScore ? "New best score!" : std::format("Best {}", bestScore).c_str(),
                         NK_TEXT_CENTERED);
            }

            nk_layout_row_dynamic(ctx, 8.f, 1);
            nk_spacing(ctx, 1);
            nk_layout_row_dynamic(ctx, 40.f, 1);
            if (!gameOver && button("RESUME")) pendingAction = PendingAction::Resume;
            if (button("RESTART")) pendingAction = PendingAction::Restart;
            if (button("MAIN MENU")) pendingAction = PendingAction::MainMenu;
        }
        nk_end(ctx);
        nk_style_pop_style_item(ctx);
        // keep the panel above the full-screen inventory window so it gets the clicks
        nk_window_set_focus(ctx, name);
    }

    void SceneMain::drawShopPanel(nk_context* ctx) {
        constexpr auto name = "Shop";
        constexpr float width = 320.f;
        constexpr float height = 330.f;
        const auto windowSize = game.getMainWindow().getSize();
        // right edge, clear of the inventory on the left
        const struct nk_rect bounds{
            static_cast<float>(windowSize.x) - width - 16.f,
            (static_cast<float>(windowSize.y) - height) / 2.f,
            width, height
        };
        inventory.setPointerBlocker(sf::FloatRect({bounds.x, bounds.y}, {bounds.w, bounds.h}));

        const auto buttonStyle = ui::nineSliceButtonStyle(game.getAssetManager().textureMap.at("red_button"));
        const auto button = [ctx, &buttonStyle](const std::string& text) {
            return styledButton(ctx, buttonStyle, text.c_str());
        };

        bool hullFull = true;
        if (playerEntity) {
            if (const auto* health = world->getECS().tryGetComponent<components::Health>(*playerEntity)) {
                hullFull = health->dead || health->current >= health->max;
            }
        }
        const bool spellRoom = inventory.hasFreeSpellSlot();
        const bool mountRoom = inventory.hasFreeTurretMount();

        nk_style_push_style_item(ctx, &ctx->style.window.fixed_background,
                                 nk_style_item_color(nk_rgba(12, 16, 24, 225)));
        nk_window_set_bounds(ctx, name, bounds);
        if (nk_begin(ctx, name, bounds, NK_WINDOW_BORDER | NK_WINDOW_NO_SCROLLBAR)) {
            nk_layout_row_dynamic(ctx, 26.f, 1);
            nk_label(ctx, std::format("SHOP - wave {} cleared", shopWave).c_str(), NK_TEXT_CENTERED);
            nk_layout_row_dynamic(ctx, 18.f, 1);
            nk_label(ctx, std::format("Scrap: {}", scrap).c_str(), NK_TEXT_CENTERED);

            const auto& offers = shop.getOffers();
            for (std::size_t i = 0; i < offers.size(); ++i) {
                const auto& [item, sold] = offers[i];
                const bool spell = item.kind == ShopItemKind::Spell;
                nk_layout_row_begin(ctx, NK_DYNAMIC, 34.f, 2);
                nk_layout_row_push(ctx, 0.6f);
                nk_label(ctx, std::format("{} ({})", item.name, spell ? "spell" : "turret").c_str(), NK_TEXT_LEFT);
                nk_layout_row_push(ctx, 0.4f);
                // only something that can be bought gets a button
                if (sold) nk_label(ctx, "SOLD", NK_TEXT_CENTERED);
                else if (!(spell ? spellRoom : mountRoom)) nk_label(ctx, spell ? "NO SLOT" : "NO MOUNT", NK_TEXT_CENTERED);
                else if (scrap < item.price) nk_label(ctx, std::format("{} scrap", item.price).c_str(), NK_TEXT_CENTERED);
                else if (button(std::format("BUY {}", item.price))) {
                    pendingShopAction = ShopAction{ShopAction::Kind::Buy, i};
                }
                nk_layout_row_end(ctx);
            }

            nk_layout_row_begin(ctx, NK_DYNAMIC, 34.f, 2);
            nk_layout_row_push(ctx, 0.6f);
            nk_label(ctx, std::format("Hull repair +{:.0f}%", Shop::RepairFraction * 100.f).c_str(), NK_TEXT_LEFT);
            nk_layout_row_push(ctx, 0.4f);
            if (hullFull) nk_label(ctx, "HULL FULL", NK_TEXT_CENTERED);
            else if (scrap < Shop::RepairPrice) nk_label(ctx, std::format("{} scrap", Shop::RepairPrice).c_str(), NK_TEXT_CENTERED);
            else if (button(std::format("REPAIR {}", Shop::RepairPrice))) {
                pendingShopAction = ShopAction{ShopAction::Kind::Repair};
            }
            nk_layout_row_end(ctx);

            nk_layout_row_dynamic(ctx, 18.f, 1);
            nk_label(ctx, shopMessage.c_str(), NK_TEXT_CENTERED);
            nk_layout_row_dynamic(ctx, 40.f, 2);
            if (scrap >= shop.rerollPrice()) {
                if (button(std::format("REROLL {}", shop.rerollPrice()))) {
                    pendingShopAction = ShopAction{ShopAction::Kind::Reroll};
                }
            } else {
                nk_label(ctx, std::format("Reroll {}", shop.rerollPrice()).c_str(), NK_TEXT_CENTERED);
            }
            if (button("NEXT WAVE")) pendingShopAction = ShopAction{ShopAction::Kind::Close};
        }
        nk_end(ctx);
        nk_style_pop_style_item(ctx);
        // the inventory window covers the whole screen; bring the shop to the front
        // while the mouse is over it, so its buttons get the clicks
        if (nk_input_is_mouse_hovering_rect(&ctx->input, bounds)) nk_window_set_focus(ctx, name);
    }

    void SceneMain::dispatchWorldEvents() {
        while (const auto event = world->getEventDispatcher().poll()) {
            game.getEventHandler().handleEvent(event);
        }
    }

    void SceneMain::createPlayer() {
        // handling and health come from the ship file, so they can be tuned without rebuilding
        const auto config = loadShipConfig();
        auto const player = world->getECS().createEntity();
        playerEntity = player;

        components::Player handling{};
        handling.thrust = shipNumber(config, "thrust", handling.thrust, false);
        handling.reverseThrust = shipNumber(config, "reverse_thrust", handling.reverseThrust, false);
        handling.turnRate = shipNumber(config, "turn_rate", handling.turnRate, false);
        handling.maxSpeed = shipNumber(config, "max_speed", handling.maxSpeed, true);
        world->getECS().addComponent<components::Player>(player, handling);
        world->getECS().addComponent<components::TurretMountLayout>(
            player, components::TurretMountLayout{loadTurretMountOffsets(config)});

        components::Transform transform{};
        transform.setRotation(sf::degrees(0));
        transform.setPosition(sf::Vector2f(game.getMainWindow().getSize().x / 2.f, game.getMainWindow().getSize().y / 2.f));
        world->getECS().addComponent<components::Transform>(player, transform);

        components::Drawable drawable{};
        drawable.sprite = game.getAssetManager().spriteMap.at("JetFighter-Var3-Spritesheet");
        world->getECS().addComponent<components::Drawable>(player, drawable);
        components::Rigidbody rigidbody{};
        rigidbody.drag = shipNumber(config, "drag", 1.2f, false);
        auto rect = drawable.sprite.value().sprite.getLocalBounds();
        const auto halfSize = rect.size / 2.f;
        const sf::FloatRect localBounds(-halfSize, rect.size);
        auto& boundingBox = world->getECS().addComponent<components::BoundingBox>(
            player, components::BoundingBox{
                utility::centeredRect(transform.getPosition(), rect.size)});
        world->getECS().addComponent<components::CollisionShape>(
            player, components::CollisionShape{{
                {0.f, -halfSize.y},
                {2.f, -15.f},
                {3.f, -5.f},
                {5.f, -4.f},
                {6.f, -2.f},
                {7.f, 0.f},
                {9.f, 2.f},
                {11.f, 4.f},
                {13.f, 6.f},
                {14.f, 7.f},
                {14.f, 14.f},
                {8.f, 15.f},
                {4.f, halfSize.y},
                {-4.f, halfSize.y},
                {-8.f, 15.f},
                {-14.f, 14.f},
                {-14.f, 7.f},
                {-13.f, 6.f},
                {-11.f, 4.f},
                {-9.f, 2.f},
                {-7.f, 0.f},
                {-6.f, -2.f},
                {-5.f, -4.f},
                {-3.f, -5.f},
                {-2.f, -15.f}
            }});
        world->getECS().addComponent<components::Hitbox>(
            player, components::Hitbox{{localBounds}});
        world->getECS().addComponent<components::Rigidbody>(player, rigidbody);
        const float playerHealth = shipNumber(config, "health", 100.f, true);
        world->getECS().addComponent<components::Health>(
            player, components::Health{
                .current = playerHealth,
                .max = playerHealth,
                .invulnerabilityTime = shipNumber(config, "invulnerability_time", 0.75f, false)});

        world->getQuadtree().insert(player, boundingBox.bounds);
    }

    void SceneMain::createEnemy(const utility::CustomEnemyDefinition& definition, const sf::Vector2f position,
                                const float healthScale) {
        auto const enemy = world->getECS().createEntity();
        // a half-built enemy (missing sprite, bad tree) would count as alive forever
        // and stall the wave, so it is removed again before the error goes on
        try {
            world->getECS().addComponent<components::Enemy>(
                enemy, components::Enemy{.definitionId = definition.id,
                                         .contactDamage = definition.contactDamage,
                                         .scoreValue = definition.score});
            if (!definition.turrets.empty()) {
                components::EnemyWeapons weapons{.turrets = {}, .range = definition.fireRange};
                for (const auto& id : definition.turrets) {
                    if (const auto turret = enemyTurrets.find(id); turret != enemyTurrets.end()) {
                        weapons.turrets.push_back(turret->second);
                    } else if (scripting::firstFailure("enemy turret " + id)) {
                        logging::warn("Enemy '{}' uses unknown turret '{}'", definition.id, id);
                    }
                }
                world->getECS().addComponent<components::EnemyWeapons>(enemy, std::move(weapons));
            }
            world->getECS().addComponent<components::BehaviorTree>(
                enemy, utility::CustomEntityLoader::createEnemyBehaviorTree(
                           game, world, enemy, definition.behaviorTree, definition.parameters));

            components::Transform transform{};
            transform.setPosition(position);
            // face the ship, so enemies arrive nose first
            sf::Angle facing = sf::degrees(0);
            if (playerEntity) {
                if (const auto* target = world->getECS().tryGetComponent<components::Transform>(*playerEntity)) {
                    if (const auto toPlayer = target->getPosition() - position; toPlayer.lengthSquared() > 0.f) {
                        facing = utility::rotationFromDirection(toPlayer);
                    }
                }
            }
            transform.setRotation(facing);
            world->getECS().addComponent<components::Transform>(enemy, transform);

            components::Drawable drawable{};
            drawable.sprite = game.getAssetManager().spriteMap.at(definition.sprite);
            world->getECS().addComponent<components::Drawable>(enemy, drawable);

            components::Rigidbody rigidbody{};
            rigidbody.drag = definition.drag;
            rigidbody.maxAcceleration = definition.maxAcceleration;
            auto rect = drawable.sprite.value().sprite.getLocalBounds();
            const auto halfSize = rect.size / 2.f;
            auto& boundingBox = world->getECS().addComponent<components::BoundingBox>(
                enemy, components::BoundingBox{
                    utility::centeredRect(transform.getPosition(), rect.size)});
            world->getECS().addComponent<components::CollisionShape>(
                enemy, components::CollisionShape{{
                    {0.f, -halfSize.y},
                    {2.f, -15.f},
                    {3.f, -5.f},
                    {5.f, -4.f},
                    {6.f, -2.f},
                    {7.f, 0.f},
                    {9.f, 2.f},
                    {11.f, 4.f},
                    {13.f, 6.f},
                    {14.f, 7.f},
                    {14.f, 14.f},
                    {8.f, 15.f},
                    {4.f, halfSize.y},
                    {-4.f, halfSize.y},
                    {-8.f, 15.f},
                    {-14.f, 14.f},
                    {-14.f, 7.f},
                    {-13.f, 6.f},
                    {-11.f, 4.f},
                    {-9.f, 2.f},
                    {-7.f, 0.f},
                    {-6.f, -2.f},
                    {-5.f, -4.f},
                    {-3.f, -5.f},
                    {-2.f, -15.f}
                }});
            world->getECS().addComponent<components::Hitbox>(
                enemy, components::Hitbox{{
                    sf::FloatRect(
                        {-halfSize.x * 0.25f, -halfSize.y},
                        {halfSize.x * 0.5f, rect.size.y}),
                    sf::FloatRect(
                        {-halfSize.x, -halfSize.y * 0.1f},
                        {halfSize.x * 0.35f, halfSize.y * 0.35f}),
                    sf::FloatRect(
                        {-halfSize.x, halfSize.y * 0.25f},
                        {halfSize.x * 0.35f, halfSize.y * 0.35f}),
                    sf::FloatRect(
                        {halfSize.x * 0.65f, -halfSize.y * 0.1f},
                        {halfSize.x * 0.35f, halfSize.y * 0.35f}),
                    sf::FloatRect(
                        {halfSize.x * 0.65f, halfSize.y * 0.25f},
                        {halfSize.x * 0.35f, halfSize.y * 0.35f})
                }});
            world->getECS().addComponent<components::Rigidbody>(enemy, rigidbody);
            const float health = definition.health * healthScale;
            world->getECS().addComponent<components::Health>(
                enemy, components::Health{.current = health, .max = health});

            world->getQuadtree().insert(enemy, boundingBox.bounds);
        } catch (...) {
            world->getECS().destroyEntity(enemy);
            throw;
        }
    }
}
