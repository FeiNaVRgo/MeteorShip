//
// Created by iformat on 10/15/26.
//

#include "SceneMain.h"
#include "Game.h"
#include "Utility/UtiFuncs.h"
#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

#include <boost/json.hpp>

#include "BTNodes/BTreeCreation.h"
#include "Components/BoundingBox.h"
#include "Components/CollisionShape.h"
#include "Components/Enemy.h"
#include "Components/Health.h"
#include "Components/Hitbox.h"
#include "Components/Player.h"
#include "Components/Rigidbody.h"
#include "Components/Transform.h"
#include "Components/TurretMountLayout.h"
#include "Events/EventSignalFactory.h"
#include "Systems/Behavior/BehaviorSystem.h"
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
#include "Systems/Drawing/DrawingSystem.h"
#include "Utility/CustomEntityLoader.h"
#include "Utility/Log.h"

namespace ms::scene_logic::scenes {
    namespace {
        constexpr auto shipConfigPath = "./assets/ships/player_ship.json";

        boost::json::object loadShipConfig() {
            std::ifstream configFile(shipConfigPath);
            if (!configFile) {
                throw std::runtime_error("Failed to open ship layout: " + std::string(shipConfigPath));
            }

            std::stringstream contents;
            contents << configFile.rdbuf();
            return boost::json::parse(contents.str()).as_object();
        }

        float loadPlayerMaxHealth() {
            constexpr float defaultHealth = 100.f;
            const auto config = loadShipConfig();
            const auto* value = config.if_contains("health");
            if (!value) {
                return defaultHealth;
            }
            if (!value->is_number()) {
                throw std::runtime_error("'health' must be a number in " + std::string(shipConfigPath));
            }
            const auto health = static_cast<float>(value->to_number<double>());
            if (health <= 0.f) {
                throw std::runtime_error("'health' must be greater than zero in " + std::string(shipConfigPath));
            }
            return health;
        }

        std::vector<sf::Vector2f> loadTurretMountOffsets() {
            const auto config = loadShipConfig();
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

    }

    SceneMain::SceneMain(Game& game, std::string name) : SceneBase(game, std::move(name)) {
        world->registerSystem<systems::PlayerSystem>();
        world->registerSystem<systems::ProjectileSystem>();
        world->registerSystem<systems::MovementSystem>();
        world->registerSystem<systems::BehaviorSystem>();
        world->registerSystem<systems::SpatialHash>();
        auto& collisionSystem = world->registerSystem<systems::CollisionSystem>();
        auto& collisionResponse = world->registerSystem<systems::CollisionResponseSystem>();
        collisionSystem.setCollisionResponseSystem(&collisionResponse);
        world->registerSystem<systems::HitSystem>();
        world->registerSystem<systems::HitResponseSystem>(game.getEventHandler());
        world->registerSystem<systems::HealthSystem>();
        world->registerSystem<systems::TurretSystem>(inventory);
        world->registerSystem<systems::AnimationSystem>();
        world->registerSystem<systems::DrawingSystem>();

        ui.root = std::make_unique<ui::UINode>();

        inventory.buildUI(*ui.root);
        utility::CustomEntityLoader loader{this->game};
        std::unordered_map<std::string, inventory::Spell> spellsById;
        for (auto& definition : loader.loadSpells()) {
            spellsById.emplace(definition.id, definition.spell);
            if (!inventory.storeSpell(std::move(definition.spell))) {
                logging::warn("Spell inventory is full; '{}' was not added", definition.id);
            }
        }
        std::size_t turretIndex = 0;
        for (auto& definition : loader.loadTurrets()) {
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
    }

    void SceneMain::init() {
        // every run starts from an empty world, whatever the last run left behind
        world->clear();
        simulationAccumulator = 0.f;
        playerDead = false;

        auto& events = game.getEventHandler();
        connections.push_back(utility::EventSignalFactory::createEventSignal<Event::RemoveEntity>(
            events,
            [this](Event::RemoveEntity const& e) { world->getECS().destroyEntity(e.entity); }));
        connections.push_back(utility::EventSignalFactory::createEventSignal<Event::PlayerDied>(
            events,
            [this](Event::PlayerDied const&) {
                if (playerDead) return;
                playerDead = true;
                logging::info("Player ship destroyed");
            }));
        connections.push_back(utility::EventSignalFactory::createEventSignal<sf::Event::KeyPressed>(
            events,
            [this](sf::Event::KeyPressed const& key) {
                if (key.code == sf::Keyboard::Key::F1) world->debugDraw = !world->debugDraw;
            }));
        createPlayer();
        // start centred on the ship so enemies spawn around it and the first frame
        // doesn't swoop in from the old view
        updateCamera(0.f, true);
        if (enemyDefinitions.empty()) {
            logging::warn("No enemy definitions loaded; the main scene starts without enemies");
            return;
        }
        auto it = std::ranges::find_if(enemyDefinitions, [](auto const& p) {
            return p.id == "scout";
        });
        if (it == enemyDefinitions.end()) {
            logging::warn("No enemy called 'scout'; spawning '{}' instead", enemyDefinitions.front().id);
            it = enemyDefinitions.begin();
        }
        for (int i = 0 ; i < 20; i++) {
            createEnemy(*it);
        }
    }

    void SceneMain::destroy() {
        for (auto& connection : connections) connection.disconnect();
        connections.clear();
        world->clear();
        playerEntity.reset();
        playerDead = false;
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

        simulationAccumulator += std::min(elapsedTime, maximumFrameTime);

        while (simulationAccumulator >= fixedTimeStep) {
            world->getECS().update(fixedTimeStep);
            // hits, deaths and removals from this step are handled before the next
            // step, so a destroyed projectile can't hit again in the same frame
            dispatchWorldEvents();
            simulationAccumulator -= fixedTimeStep;
        }

        updateCamera(elapsedTime, false);
        auto& window = game.getMainWindow();
        window.setView(world->getCamera());
        starfield.draw(window, world->getCamera());
        if (world->debugDraw) world->getQuadtree().draw(window);
        world->getECS().render();

        dispatchWorldEvents();
    }

    void SceneMain::dispatchWorldEvents() {
        while (const auto event = world->getEventDispatcher().poll()) {
            game.getEventHandler().handleEvent(event);
        }
    }
    void SceneMain::createPlayer() {
        auto const player = world->getECS().createEntity();
        playerEntity = player;

        world->getECS().addComponent<components::Player>(player);
        world->getECS().addComponent<components::TurretMountLayout>(
            player, components::TurretMountLayout{loadTurretMountOffsets()});

        components::Transform transform{};
        transform.setRotation(sf::degrees(0));
        transform.setPosition(sf::Vector2f(game.getMainWindow().getSize().x / 2.f, game.getMainWindow().getSize().y / 2.f));
        world->getECS().addComponent<components::Transform>(player, transform);

        components::Drawable drawable{};
        drawable.sprite = game.getAssetManager().spriteMap.at("JetFighter-Var3-Spritesheet");
        world->getECS().addComponent<components::Drawable>(player, drawable);
        components::Rigidbody rigidbody{};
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
        const float playerHealth = loadPlayerMaxHealth();
        world->getECS().addComponent<components::Health>(
            player, components::Health{.current = playerHealth, .max = playerHealth});

        world->getQuadtree().insert(player, boundingBox.bounds);
    }

    void SceneMain::createEnemy() {
        if (enemyDefinitions.empty()) {
            throw std::runtime_error("No custom enemy definitions were loaded.");
        }
        createEnemy(enemyDefinitions.front());
    }

    void SceneMain::createEnemy(const utility::CustomEnemyDefinition& definition) {
        auto const enemy = world->getECS().createEntity();
        std::size_t enemyIndex = 0;
        world->getECS().view<components::Enemy>().each(
            [&enemyIndex](const ecs::Entity, const components::Enemy&) {
                ++enemyIndex;
            });

        world->getECS().addComponent<components::Enemy>(enemy);
        world->getECS().addComponent<components::BehaviorTree>(
            enemy, utility::CustomEntityLoader::createEnemyBehaviorTree(
                       game, world, enemy, definition.behaviorTree, definition.parameters));

        components::Transform transform{};
        transform.setRotation(sf::degrees(0));
        // the formation sits a quarter screen to the right of the camera centre
        const auto& camera = world->getCamera();
        const sf::Vector2f spawnCenter =
            camera.getCenter() + sf::Vector2f(camera.getSize().x * 0.25f, 0.f);
        constexpr std::size_t spawnColumns = 8;
        constexpr float spawnSpacing = 48.f;
        const auto column = enemyIndex % spawnColumns;
        const auto row = enemyIndex / spawnColumns;
        transform.setPosition({
            spawnCenter.x +
                (static_cast<float>(column) - (spawnColumns - 1) / 2.f) * spawnSpacing,
            spawnCenter.y +
                (static_cast<float>(row) - 3.f) * spawnSpacing
        });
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
        world->getECS().addComponent<components::Health>(
            enemy, components::Health{.current = definition.health, .max = definition.health});

        world->getQuadtree().insert(enemy, boundingBox.bounds);


    }
}
