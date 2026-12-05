#include "game/SceneLogic/EntityFactory.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

#include <boost/json.hpp>
#include <SFML/Graphics/VertexArray.hpp>

#include "engine/BTNodes/BTContext.h"
#include "game/Components/ActionEffects.h"
#include "engine/Components/BehaviorTree.h"
#include "engine/Components/BoundingBox.h"
#include "engine/Components/CollisionShape.h"
#include "engine/Components/Drawable.h"
#include "game/Components/Enemy.h"
#include "game/Components/EnemyWeapons.h"
#include "game/Components/Health.h"
#include "engine/Components/Hitbox.h"
#include "engine/Components/Light.h"
#include "engine/Components/Obstacle.h"
#include "game/Components/Pickup.h"
#include "game/Components/Player.h"
#include "engine/Components/Rigidbody.h"
#include "engine/Components/Transform.h"
#include "game/Components/TurretMountLayout.h"
#include "game/Systems/Drawing/Actions.h"
#include "game/Content/RockOutline.h"
#include "game/Content/ShapeJson.h"
#include "engine/ECS/World.h"
#include "game/Game.h"
#include "game/SceneLogic/Catalog.h"
#include "engine/Utility/Log.h"
#include "engine/Utility/Math.h"
#include "engine/Utility/Random.h"

namespace ms::scene_logic {
    namespace {
        // What the player ship and every enemy share: a sprite that is also the fallback
        // collision outline and hitbox, a rigidbody and health.
        struct BodySpec {
            engine::components::Transform transform;
            engine::components::Drawable drawable;       // must have a sprite
            engine::components::Rigidbody rigidbody;
            std::vector<sf::Vector2f> outline;   // empty: the sprite's rectangle
            std::vector<sf::FloatRect> hitboxes; // empty: the sprite's rectangle
            components::Health health;
        };

        // adds the body's components and puts it in the spatial index
        void attachBody(engine::World& world, const engine::ecs::Entity entity, BodySpec body) {
            auto& ecs = world.getECS();
            const sf::Vector2f spriteSize = body.drawable.sprite.value().sprite.getLocalBounds().size;
            const sf::Vector2f position = body.transform.getPosition();

            // the outline and hitboxes come from the JSON, or the sprite's rectangle (L4)
            if (body.outline.empty()) body.outline = content::shape_json::rectangleOutline(spriteSize);
            if (body.hitboxes.empty()) body.hitboxes = content::shape_json::rectangleHitboxes(spriteSize);

            ecs.addComponent<engine::components::Transform>(entity, body.transform);
            ecs.addComponent<engine::components::Drawable>(entity, std::move(body.drawable));
            const auto& bounds = ecs.addComponent<engine::components::BoundingBox>(
                entity, engine::components::BoundingBox{engine::utility::centeredRect(position, spriteSize)}).bounds;
            ecs.addComponent<engine::components::CollisionShape>(entity, engine::components::CollisionShape{std::move(body.outline)});
            ecs.addComponent<engine::components::Hitbox>(
                entity, engine::components::Hitbox{{body.hitboxes.begin(), body.hitboxes.end()}});
            ecs.addComponent<engine::components::Rigidbody>(entity, body.rigidbody);
            ecs.addComponent<components::Health>(entity, body.health);
            // indexed now so it can be hit before the next rebuild
            world.getSpatialIndex().insertNew(entity, bounds);
        }

        // the colour, `brightness` times as bright
        sf::Color shaded(const sf::Color color, const float brightness) {
            const auto channel = [brightness](const std::uint8_t value) {
                return static_cast<std::uint8_t>(std::clamp(static_cast<float>(value) * brightness, 0.f, 255.f));
            };
            return {channel(color.r), channel(color.g), channel(color.b), color.a};
        }

        engine::components::Drawable drawableOf(const engine::graphics::AnimatedSprite& sprite) {
            engine::components::Drawable drawable;
            drawable.sprite = sprite.createInstance();
            return drawable;
        }
    }

    engine::ecs::Entity EntityFactory::createPlayer(const content::ShipDefinition& ship, const sf::Vector2f position) {
        auto& ecs = world->getECS();
        const auto player = ecs.createEntity();
        ecs.addComponent<components::Player>(player, ship.handling);
        ecs.addComponent<components::TurretMountLayout>(player, components::TurretMountLayout{ship.turretMounts});
        // how it collects things (its "pickups"), and the E key
        ecs.addComponent<components::PickupReach>(player, components::PickupReach{.tuning = ship.pickups});

        BodySpec body{
            .drawable = drawableOf(game.getAssetManager().sprite(ship.sprite)),
            .rigidbody = {.drag = ship.drag},
            .outline = ship.collisionShape,
            .hitboxes = ship.hitboxes,
            .health = {.current = ship.health, .max = ship.health, .invulnerabilityTime = ship.invulnerabilityTime},
        };
        body.transform.setPosition(position);
        attachBody(*world, player, std::move(body));
        attachLook(player, ship.light, ship.effects);
        if (ship.resistances) ecs.addComponent<components::Resistances>(player, *ship.resistances);
        if (ship.onDamage) ecs.addComponent<components::OnDamage>(player, components::OnDamage{ship.onDamage});
        if (auto* drawable = ecs.tryGetComponent<engine::components::Drawable>(player)) drawable->glow = ship.glow;
        systems::triggerAction(*world, "spawn", player, position);
        return player;
    }

    engine::ecs::Entity EntityFactory::createEnemy(const content::EnemyDefinition& definition, const sf::Vector2f position,
                                           const float healthScale, const std::optional<sf::Vector2f> facing) {
        auto& ecs = world->getECS();
        const auto enemy = ecs.createEntity();
        try {
            ecs.addComponent<components::Enemy>(enemy, components::Enemy{.definitionId = definition.id,
                                                                         .contactDamage = definition.contactDamage,
                                                                         .scoreValue = definition.score,
                                                                         .hooks = definition.hooks,
                                                                         .farDistance = definition.farDistance,
                                                                         .removeWhenFar = definition.removeWhenFar});
            if (!definition.turrets.empty()) {
                components::EnemyWeapons weapons{
                    .turrets = {}, .range = definition.fireRange, .autoFire = definition.autoFire};
                for (const auto& id : definition.turrets) {
                    if (const auto* turret = catalog.findTurret(id)) {
                        weapons.turrets.push_back(*turret);
                    } else {
                        engine::logging::writeOnce<engine::logging::Level::Warn>("enemy turret " + id, "Enemy '{}' uses unknown turret '{}'",
                                                                 definition.id, id);
                    }
                }
                ecs.addComponent<components::EnemyWeapons>(enemy, std::move(weapons));
            }

            // the tree's nodes find the enemy, its world and the player through the blackboard
            auto& trees = game.getBehaviorTrees();
            auto blackboard = BT::Blackboard::create(trees.getGlobalBlackboard());
            const auto player = ecs.first<components::Player>();
            blackboard->set("bt_context", engine::bt_nodes::BTContext{
                .world = world,
                .entity = enemy,
                .playerEntity = player == engine::ecs::NullEntity ? std::nullopt : std::optional(player),
            });
            blackboard->set("bt_parameters", boost::json::serialize(boost::json::value(definition.parameters)));
            ecs.addComponent<engine::components::BehaviorTree>(
                enemy, engine::components::BehaviorTree{
                           .BTTree = std::make_shared<BT::Tree>(trees.createTree(definition.behaviorTree, blackboard)),
                           .blackboard = blackboard});

            const float health = definition.health * healthScale;
            BodySpec body{
                .drawable = drawableOf(game.getAssetManager().sprite(definition.sprite)),
                .rigidbody = {.drag = definition.drag, .maxAcceleration = definition.maxAcceleration},
                .outline = definition.collisionShape,
                .hitboxes = definition.hitboxes,
                .health = {.current = health, .max = health},
            };
            body.transform.setPosition(position);
            body.transform.setScale({definition.scale, definition.scale});
            if (definition.color) body.drawable.sprite->sprite.setColor(*definition.color);
            // arrive nose first
            if (facing && (*facing - position).lengthSquared() > 0.f) {
                body.transform.setRotation(engine::utility::rotationFromDirection(*facing - position));
            }
            attachBody(*world, enemy, std::move(body));
            attachLook(enemy, definition.light, definition.effects);
            if (definition.resistances) ecs.addComponent<components::Resistances>(enemy, *definition.resistances);
            if (definition.healthBar) ecs.addComponent<components::HealthBar>(enemy, *definition.healthBar);
            if (definition.onDamage) {
                ecs.addComponent<components::OnDamage>(enemy, components::OnDamage{definition.onDamage});
            }
            if (auto* drawable = ecs.tryGetComponent<engine::components::Drawable>(enemy)) drawable->glow = definition.glow;
        } catch (...) {
            ecs.destroyEntity(enemy);
            throw;
        }
        // its Lua on_spawn sees the finished enemy, and may change it before "spawn" shows it
        if (const auto* made = ecs.tryGetComponent<components::Enemy>(enemy)) {
            components::runEnemyHook(*made, &components::EnemyHooks::onSpawn, {.world = *world, .entity = enemy});
        }
        if (ecs.isEntityAlive(enemy)) {
            systems::triggerAction(*world, "spawn", enemy, position);
            world->getEventDispatcher().push(engine::Event::EnemySpawned{.entity = enemy});
        }
        return enemy;
    }

    //TODO:
    //this is hard coded and wrong, rock outline should have been sandboxes as a lua body constructor for entity that is rock-like
    engine::ecs::Entity EntityFactory::createObstacle(const content::ObstacleDefinition& definition, const sf::Vector2f position,
                                              engine::components::ObstaclePlacement placement) {
        auto& ecs = world->getECS();
        if (placement.seed == 0) {
            placement.seed = engine::utility::random().integer<std::uint64_t>(1, std::numeric_limits<std::uint64_t>::max());
        }
        const float scale = std::clamp(placement.scale, 0.1f, 8.f);
        const float radius = definition.radius * scale;
        auto outline = content::rockOutline(placement.seed, radius, definition.corners, definition.roughness);

        const auto entity = ecs.createEntity();
        auto& transform = ecs.addComponent<engine::components::Transform>(entity);
        transform.setPosition(position);
        transform.setRotation(sf::degrees(placement.rotation));

        // a fan from the middle, lit from the top left; the shading turns with the rock
        const sf::Vector2f light = sf::Vector2f(-0.6f, -0.8f);
        sf::VertexArray rock(sf::PrimitiveType::TriangleFan, outline.size() + 2);
        rock[0] = sf::Vertex{{0.f, 0.f}, shaded(definition.color, 1.1f)};
        for (std::size_t i = 0; i < outline.size(); ++i) {
            const auto point = outline[i];
            const float facing = point.lengthSquared() > 0.f ? point.normalized().dot(light) : 0.f;
            rock[i + 1] = sf::Vertex{point, shaded(definition.color, 0.75f + 0.3f * facing)};
        }
        rock[outline.size() + 1] = rock[1];
        engine::components::Drawable drawable;
        drawable.vertices = std::move(rock);
        drawable.glow = definition.glow;
        ecs.addComponent<engine::components::Drawable>(entity, std::move(drawable));

        const auto& bounds = ecs.addComponent<engine::components::BoundingBox>(
            entity, engine::components::BoundingBox{engine::utility::centeredRect(position, {radius * 2.f, radius * 2.f})}).bounds;
        ecs.addComponent<engine::components::CollisionShape>(entity, engine::components::CollisionShape{std::move(outline)});
        // shots hit a square about the size of the rock's body
        const float side = radius * 1.25f;
        ecs.addComponent<engine::components::Hitbox>(
            entity, engine::components::Hitbox{{engine::components::OBB2D(sf::FloatRect({-side / 2.f, -side / 2.f}, {side, side}))}});
        ecs.addComponent<engine::components::Rigidbody>(
            entity, engine::components::Rigidbody{.velocity = placement.velocity, .spin = placement.spin});
        if (definition.health > 0.f) {
            // a rock twice as big has four times the rock to get through
            const float health = definition.health * scale * scale;
            ecs.addComponent<components::Health>(entity, components::Health{.current = health, .max = health});
        }
        ecs.addComponent<engine::components::Obstacle>(
            entity, engine::components::Obstacle{.definitionId = definition.id, .scale = scale, .seed = placement.seed});
        attachLook(entity, std::nullopt, definition.effects);
        // indexed now so it can be hit before the next rebuild
        world->getSpatialIndex().insertNew(entity, bounds);
        return entity;
    }

    void EntityFactory::attachLook(const engine::ecs::Entity entity, const std::optional<engine::components::Light>& light,
                                   const std::shared_ptr<const content::ActionTable>& effects) {
        auto& ecs = world->getECS();
        if (light) ecs.addComponent<engine::components::Light>(entity, *light);
        if (effects) ecs.addComponent<components::ActionEffects>(entity, components::ActionEffects{effects});
    }

    void EntityFactory::dropLoot(const content::EnemyDefinition& enemy, const sf::Vector2f position) {
        if (enemy.scrap > 0) spawnScrap(enemy.scrap, position);
        auto& random = engine::utility::random();
        if (enemy.loot.empty() || enemy.dropChance <= 0.f || !random.chance(enemy.dropChance)) return;
        const auto& spellId = enemy.loot[random.integer<std::size_t>(0, enemy.loot.size() - 1)];
        const auto* spell = catalog.findSpell(spellId);
        if (!spell) {
            engine::logging::writeOnce<engine::logging::Level::Warn>("loot " + spellId, "Loot names unknown spell '{}'", spellId);
            return;
        }
        // loot doesn't wait around forever
        spawnItem(*spell, position, {}, components::Pickup{}.lifeLeft);
    }

    void EntityFactory::breakObstacle(const engine::ecs::Entity obstacle, const sf::Vector2f position) {
        auto& ecs = world->getECS();
        // copied: spawning adds components, which may move these
        const auto rock = ecs.getComponent<engine::components::Obstacle>(obstacle);
        const auto* body = ecs.tryGetComponent<engine::components::Rigidbody>(obstacle);
        const sf::Vector2f drift = body ? body->velocity : sf::Vector2f{};
        const auto* definition = catalog.findObstacle(rock.definitionId);
        if (!definition) return;
        const int value = static_cast<int>(std::lround(static_cast<float>(definition->scrap) * rock.scale * rock.scale));
        if (value > 0) spawnScrap(value, position);

        const float pieceScale = rock.scale * definition->splitScale;
        const auto* piece = definition->splitInto.empty() ? nullptr : catalog.findObstacle(definition->splitInto);
        if (!piece || definition->splitCount <= 0 || pieceScale < definition->splitMinScale) return;
        auto& random = engine::utility::random();
        const float turn = random.uniform(0.f, 360.f);
        const float offset = piece->radius * pieceScale * 0.6f;
        for (int i = 0; i < definition->splitCount; ++i) {
            // spread evenly around, flying apart from where the rock was
            const auto direction = sf::Vector2f(1.f, sf::degrees(turn + 360.f * static_cast<float>(i) /
                                                                     static_cast<float>(definition->splitCount)));
            const auto made = createObstacle(
                *piece, position + direction * offset,
                {.scale = pieceScale, .rotation = random.uniform(0.f, 360.f),
                 .velocity = drift + direction * random.uniform(40.f, 110.f), .spin = random.uniform(-60.f, 60.f)});
            // kept by the chunk it is in, like the rock was, so it is saved with it
            (void)world->getChunks().takeIn(ecs, made);
        }
    }

    engine::ecs::Entity EntityFactory::spawnItem(inventory::Spell spell, const sf::Vector2f position,
                                         const sf::Vector2f velocity, const float life) {
        components::Pickup pickup{.lifeLeft = life, .interact = true, .label = spell.getName(), .velocity = velocity};
        const auto* icon = spell.getIcon();
        const std::optional<sf::Sprite> look = icon ? std::optional(*icon) : std::nullopt;
        pickup.spell = std::make_shared<const inventory::Spell>(std::move(spell));
        return spawnItemPickup(std::move(pickup), position, look, sf::Color(140, 190, 255));
    }

    engine::ecs::Entity EntityFactory::spawnItem(inventory::Turret turret, const sf::Vector2f position,
                                         const sf::Vector2f velocity, const float life) {
        components::Pickup pickup{.lifeLeft = life, .interact = true, .label = turret.getName(), .velocity = velocity};
        const auto* icon = turret.getIcon();
        const std::optional<sf::Sprite> look = icon ? std::optional(*icon) : std::nullopt;
        pickup.turret = std::make_shared<const inventory::Turret>(std::move(turret));
        return spawnItemPickup(std::move(pickup), position, look, sf::Color(255, 160, 90));
    }

    engine::ecs::Entity EntityFactory::spawnItemPickup(components::Pickup pickup, const sf::Vector2f position,
                                               const std::optional<sf::Sprite>& icon, const sf::Color fallback) {
        auto& ecs = world->getECS();
        const auto entity = ecs.createEntity();
        auto& transform = ecs.addComponent<engine::components::Transform>(entity);
        transform.setPosition(position);
        engine::components::Drawable drawable;
        drawable.glow = game.getLook().pickups.lootGlow; // loot stands out against the dark
        if (icon) {
            transform.setScale({2.f, 2.f});
            drawable.sprite = engine::graphics::AnimatedSprite::fromSprite(*icon);
        } else {
            // no icon: a small coloured diamond, so it can still be found
            constexpr float radius = 8.f;
            sf::VertexArray diamond(sf::PrimitiveType::TriangleFan, 4);
            const sf::Vector2f corners[] = {{0.f, -radius}, {radius, 0.f}, {0.f, radius}, {-radius, 0.f}};
            for (std::size_t i = 0; i < 4; ++i) diamond[i] = sf::Vertex{corners[i], fallback};
            drawable.vertices = std::move(diamond);
        }
        ecs.addComponent<engine::components::Drawable>(entity, std::move(drawable));
        ecs.addComponent<components::Pickup>(entity, std::move(pickup));
        return entity;
    }

    engine::ecs::Entity EntityFactory::spawnScrap(const int value, const sf::Vector2f position, const float life) {
        auto& ecs = world->getECS();
        auto& random = engine::utility::random();
        const auto entity = ecs.createEntity();
        // a little off the wreck, so it doesn't sit under a dropped spell
        ecs.addComponent<engine::components::Transform>(entity).setPosition(
            position + sf::Vector2f(random.uniform(-12.f, 12.f), random.uniform(-12.f, 12.f)));

        // a gold diamond, a bit bigger for more scrap
        const float radius = 5.f + std::min(static_cast<float>(value), 20.f) * 0.3f;
        sf::VertexArray diamond(sf::PrimitiveType::TriangleFan, 4);
        const sf::Vector2f corners[] = {{0.f, -radius}, {radius * 0.7f, 0.f}, {0.f, radius}, {-radius * 0.7f, 0.f}};
        const auto& look = game.getLook().pickups;
        for (std::size_t i = 0; i < 4; ++i) diamond[i] = sf::Vertex{corners[i], look.scrapColor};
        engine::components::Drawable drawable;
        drawable.vertices = std::move(diamond);
        drawable.glow = look.scrapGlow;
        ecs.addComponent<engine::components::Drawable>(entity, std::move(drawable));
        ecs.addComponent<components::Pickup>(entity,
                                             components::Pickup{.scrap = value, .lifeLeft = life, .magnetic = true});
        return entity;
    }
}
