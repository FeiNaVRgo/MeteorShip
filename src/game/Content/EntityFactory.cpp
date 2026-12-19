#include "game/Content/EntityFactory.h"
#include "game/Enemies/EnemyEvents.h"
#include "game/Ship/ShipEvents.h"
#include "engine/ECS/Recipe.h"
#include "game/Saves/HeldItem.h"
#include "game/Saves/RunState.h"
#include "game/World/Spawners.h"
#include "engine/Saves/SavedEntity.h"
#include "engine/Saves/Serialization.h"
#include "engine/Spatial/EntityMakers.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <string>
#include <utility>
#include <vector>

#include <boost/json.hpp>
#include <SFML/Graphics/VertexArray.hpp>

#include "game/Enemies/Behavior/EnemyContext.h"
#include "game/Drawing/ActionEffects.h"
#include "engine/Behavior/BehaviorTree.h"
#include "engine/Physics/BoundingBox.h"
#include "engine/Physics/CollisionShape.h"
#include "engine/Graphics/Drawable.h"
#include "game/Enemies/Enemy.h"
#include "game/Enemies/EnemyWeapons.h"
#include "game/Combat/Health.h"
#include "game/Combat/Queries.h"
#include "engine/Physics/Hitbox.h"
#include "engine/Graphics/Light.h"
#include "game/Inventory/Pickup.h"
#include "game/Ship/Player.h"
#include "engine/Physics/Rigidbody.h"
#include "engine/ECS/Transform.h"
#include "game/Ship/TurretMountLayout.h"
#include "game/Drawing/Actions.h"
#include "game/Content/ShapeJson.h"
#include "engine/ECS/World.h"
#include "game/Game.h"
#include "game/Content/Catalog.h"
#include "engine/Core/Log.h"
#include "engine/Core/Math.h"
#include "engine/Core/Random.h"

namespace ms::content {
    namespace {
        // What the player ship and every enemy share: a sprite that is also the fallback
        // collision outline and hitbox, a rigidbody and health.
        struct BodySpec {
            engine::ecs::Transform transform;
            engine::graphics::Drawable drawable;       // must have a sprite
            engine::physics::Rigidbody rigidbody;
            std::vector<sf::Vector2f> outline;   // empty: the sprite's rectangle
            std::vector<sf::FloatRect> hitboxes; // empty: the sprite's rectangle
            combat::Health health;
        };

        // adds the body's components and puts it in the spatial index
        void attachBody(engine::World& world, const engine::ecs::Entity entity, BodySpec body) {
            auto& ecs = world.getECS();
            const sf::Vector2f spriteSize = body.drawable.sprite.value().sprite.getLocalBounds().size;
            const sf::Vector2f position = body.transform.getPosition();

            // the outline and hitboxes come from the JSON, or the sprite's rectangle (L4)
            if (body.outline.empty()) body.outline = content::shape_json::rectangleOutline(spriteSize);
            if (body.hitboxes.empty()) body.hitboxes = content::shape_json::rectangleHitboxes(spriteSize);

            ecs.addComponent<engine::ecs::Transform>(entity, body.transform);
            ecs.addComponent<engine::graphics::Drawable>(entity, std::move(body.drawable));
            const auto& bounds = ecs.addComponent<engine::physics::BoundingBox>(
                entity, engine::physics::BoundingBox{engine::core::centeredRect(position, spriteSize)}).bounds;
            ecs.addComponent<engine::physics::CollisionShape>(entity, engine::physics::CollisionShape{std::move(body.outline)});
            ecs.addComponent<engine::physics::Hitbox>(
                entity, engine::physics::Hitbox{{body.hitboxes.begin(), body.hitboxes.end()}});
            ecs.addComponent<engine::physics::Rigidbody>(entity, body.rigidbody);
            ecs.addComponent<combat::Health>(entity, body.health);
            // indexed now so it can be hit before the next rebuild
            world.getSpatialIndex().insertNew(entity, bounds);
        }

        engine::graphics::Drawable drawableOf(const engine::graphics::AnimatedSprite& sprite) {
            engine::graphics::Drawable drawable;
            drawable.sprite = sprite.createInstance();
            return drawable;
        }
    }

    engine::ecs::Entity EntityFactory::createPlayer(const content::ShipDefinition& ship, const sf::Vector2f position) {
        auto& ecs = world->getECS();
        const auto player = ecs.createEntity();
        ecs.addComponent<ship::Player>(player, ship.handling);
        ecs.addComponent<ship::TurretMountLayout>(player, ship::TurretMountLayout{ship.turretMounts});
        // how it collects things (its "pickups"), and the E key
        ecs.addComponent<inventory::PickupReach>(player, inventory::PickupReach{.tuning = ship.pickups});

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
        if (ship.resistances) ecs.addComponent<combat::Resistances>(player, *ship.resistances);
        if (ship.onDamage) ecs.addComponent<combat::OnDamage>(player, combat::OnDamage{ship.onDamage});
        if (auto* drawable = ecs.tryGetComponent<engine::graphics::Drawable>(player)) {
            drawable->glow = ship.glow;
            if (ship.color && drawable->sprite) drawable->sprite->sprite.setColor(*ship.color);
        }
        world->raise(ship::PlayerSpawned{.entity = player, .position = position});
        return player;
    }

    engine::ecs::Entity EntityFactory::createEnemy(const content::EnemyDefinition& definition, const sf::Vector2f position,
                                           const float healthScale, const std::optional<sf::Vector2f> facing) {
        auto& ecs = world->getECS();
        const auto enemy = ecs.createEntity();
        try {
            ecs.addComponent<enemies::Enemy>(enemy, enemies::Enemy{.definitionId = definition.id,
                                                                         .contactDamage = definition.contactDamage,
                                                                         .scoreValue = definition.score,
                                                                         .hooks = definition.hooks,
                                                                         .farDistance = definition.farDistance,
                                                                         .removeWhenFar = definition.removeWhenFar});
            if (!definition.turrets.empty()) {
                enemies::EnemyWeapons weapons{
                    .turrets = {}, .range = definition.fireRange, .autoFire = definition.autoFire};
                for (const auto& id : definition.turrets) {
                    if (const auto* turret = catalog.findTurret(id)) {
                        weapons.turrets.push_back(*turret);
                    } else {
                        engine::log::writeOnce<engine::log::Level::Warn>("enemy turret " + id, "Enemy '{}' uses unknown turret '{}'",
                                                                 definition.id, id);
                    }
                }
                ecs.addComponent<enemies::EnemyWeapons>(enemy, std::move(weapons));
            }

            // the tree's nodes find the enemy, its world and the player through the blackboard
            auto& trees = game.getBehaviorTrees();
            auto blackboard = BT::Blackboard::create(trees.getGlobalBlackboard());
            const auto player = ecs.first<ship::Player>();
            enemies::behavior::EnemyContext context;
            context.world = world;
            context.entity = enemy;
            if (player != engine::ecs::NullEntity) context.playerEntity = player;
            blackboard->set(engine::behavior::ContextKey, context);
            blackboard->set("bt_parameters", boost::json::serialize(boost::json::value(definition.parameters)));
            ecs.addComponent<engine::behavior::BehaviorTree>(
                enemy, engine::behavior::BehaviorTree{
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
                body.transform.setRotation(engine::core::rotationFromDirection(*facing - position));
            }
            attachBody(*world, enemy, std::move(body));
            attachLook(enemy, definition.light, definition.effects);
            if (definition.resistances) ecs.addComponent<combat::Resistances>(enemy, *definition.resistances);
            if (definition.healthBar) ecs.addComponent<combat::HealthBar>(enemy, *definition.healthBar);
            if (definition.onDamage) {
                ecs.addComponent<combat::OnDamage>(enemy, combat::OnDamage{definition.onDamage});
            }
            if (auto* drawable = ecs.tryGetComponent<engine::graphics::Drawable>(enemy)) drawable->glow = definition.glow;
        } catch (...) {
            ecs.destroyEntity(enemy);
            throw;
        }
        // its Lua on_spawn sees the finished enemy, and may change it before "spawn" shows it
        if (const auto* made = ecs.tryGetComponent<enemies::Enemy>(enemy)) {
            enemies::runEnemyHook(*made, &enemies::EnemyHooks::onSpawn, {.world = *world, .entity = enemy});
        }
        if (ecs.isEntityAlive(enemy)) {
            // made again from its definition (a stored chunk's, a saved run's)
            ecs.addComponent<engine::ecs::Recipe>(
                enemy, engine::ecs::Recipe{.kind = std::string(world::recipe_kind::Enemy), .id = definition.id});
            world->raise(enemies::EnemySpawned{.entity = enemy, .position = position});
        }
        return enemy;
    }

    void EntityFactory::registerMakers(engine::spatial::EntityMakers& makers) {
        using engine::spatial::EntityRecipe;
        // summoners, enemies that split on death, a chunk's...: full health, facing the ship.
        // Logged, and NullEntity, when there are no enemies at all or it fails.
        makers.add(std::string(world::recipe_kind::Enemy), {.make = [this](const EntityRecipe& recipe) {
            const auto& id = recipe.id;
            const auto* definition = catalog.findEnemy(id);
            if (!definition) {
                engine::log::writeOnce<engine::log::Level::Warn>("spawn_enemy " + id, "spawn_enemy: no enemy '{}'", id);
                return engine::ecs::NullEntity;
            }
            try {
                auto& ecs = world->getECS();
                return createEnemy(*definition, recipe.position, 1.f, combat::positionOf(ecs, ecs.first<ship::Player>()));
            } catch (const std::exception& error) {
                engine::log::writeOnce<engine::log::Level::Error>(
                    "spawn_enemy failed " + id, "spawn_enemy '{}' failed: {}", id, error.what());
                return engine::ecs::NullEntity;
            }
        }});
        makers.add(std::string(world::recipe_kind::Scrap), {
            .make = [this](const EntityRecipe& recipe) {
                const auto scrap = world::scrapOf(recipe.data);
                return spawnScrap(scrap.value, recipe.position, scrap.life);
            },
            .dataOf = [](const engine::saves::SavedEntity& saved) {
                const auto pickup = engine::saves::savedComponent<inventory::Pickup>(saved);
                return world::scrapData({.value = pickup ? pickup->scrap : 0,
                                         .life = pickup ? pickup->lifeLeft : inventory::Pickup::Forever});
            }});
        // a spell or turret with the uses, slots and mana it had; its saved Pickup and
        // Transform are put back on it after
        makers.add(std::string(world::recipe_kind::Item), {
            .make = [this](const EntityRecipe& recipe) {
                if (!recipe.data.is_object()) return engine::ecs::NullEntity;
                const auto item = engine::saves::decode<saves::ItemSave>(recipe.data);
                if (item.spell) {
                    if (auto spell = saves::loadSpell(catalog, *item.spell)) return spawnItem(std::move(*spell), recipe.position);
                } else if (item.turret) {
                    if (auto turret = saves::loadTurret(catalog, *item.turret)) return spawnItem(std::move(*turret), recipe.position);
                }
                return engine::ecs::NullEntity;
            },
            .dataOf = [](const engine::saves::SavedEntity& saved) {
                const auto held = engine::saves::savedComponent<saves::HeldItem>(saved);
                return held ? engine::saves::encode(held->item) : boost::json::value();
            }});
    }

    void EntityFactory::attachLook(const engine::ecs::Entity entity, const std::optional<engine::graphics::Light>& light,
                                   const std::shared_ptr<const content::ActionTable>& effects) {
        auto& ecs = world->getECS();
        if (light) ecs.addComponent<engine::graphics::Light>(entity, *light);
        if (effects) ecs.addComponent<drawing::ActionEffects>(entity, drawing::ActionEffects{effects});
    }

    void EntityFactory::dropLoot(const content::EnemyDefinition& enemy, const sf::Vector2f position,
                                 const run::LootContext& context) {
        if (enemy.scrap > 0) spawnScrap(enemy.scrap, position);
        if (enemy.lootTable.empty()) return;
        // the enemy's own drop_chance, when it has one, in place of the table's
        const auto drops = catalog.getLoot().roll(enemy.lootTable, context, engine::core::random(), enemy.dropChance);
        // loot doesn't wait around forever
        (void)spawnDrops(drops, position, inventory::Pickup{}.lifeLeft);
    }

    std::vector<engine::ecs::Entity> EntityFactory::spawnLoot(const std::string& table, const sf::Vector2f position,
                                                              const run::LootContext& context, const float life) {
        return spawnDrops(catalog.getLoot().roll(table, context, engine::core::random()), position, life);
    }

    std::vector<engine::ecs::Entity> EntityFactory::spawnDrops(const std::vector<run::LootDrop>& drops, const sf::Vector2f position,
                                                               const float life) {
        std::vector<engine::ecs::Entity> made;
        auto& random = engine::core::random();
        for (std::size_t index = 0; index < drops.size(); ++index) {
            const auto& drop = drops[index];
            // more than one: spread out a little, so each can be picked up on its own
            const sf::Vector2f spot = drops.size() == 1 ? position
                                    : position + sf::Vector2f(random.uniform(-28.f, 28.f), random.uniform(-28.f, 28.f));
            engine::ecs::Entity entity = engine::ecs::NullEntity;
            switch (drop.kind) {
                case run::LootDrop::Kind::Spell:
                    if (const auto* spell = catalog.findSpell(drop.id)) entity = spawnItem(*spell, spot, {}, life);
                    break;
                case run::LootDrop::Kind::Turret:
                    if (const auto* turret = catalog.findTurret(drop.id)) entity = spawnItem(*turret, spot, {}, life);
                    break;
                case run::LootDrop::Kind::Scrap:
                    if (drop.amount > 0) entity = spawnScrap(drop.amount, spot, life);
                    break;
            }
            if (entity != engine::ecs::NullEntity) made.push_back(entity);
        }
        return made;
    }

    engine::ecs::Entity EntityFactory::spawnItem(inventory::Spell spell, const sf::Vector2f position,
                                         const sf::Vector2f velocity, const float life) {
        inventory::Pickup pickup{.lifeLeft = life, .interact = true, .label = spell.getName(), .velocity = velocity};
        const auto* icon = spell.getIcon();
        const std::optional<sf::Sprite> look = icon ? std::optional(*icon) : std::nullopt;
        pickup.spell = std::make_shared<const inventory::Spell>(std::move(spell));
        return spawnItemPickup(std::move(pickup), position, look, sf::Color(140, 190, 255));
    }

    engine::ecs::Entity EntityFactory::spawnItem(inventory::Turret turret, const sf::Vector2f position,
                                         const sf::Vector2f velocity, const float life) {
        inventory::Pickup pickup{.lifeLeft = life, .interact = true, .label = turret.getName(), .velocity = velocity};
        const auto* icon = turret.getIcon();
        const std::optional<sf::Sprite> look = icon ? std::optional(*icon) : std::nullopt;
        pickup.turret = std::make_shared<const inventory::Turret>(std::move(turret));
        return spawnItemPickup(std::move(pickup), position, look, sf::Color(255, 160, 90));
    }

    engine::ecs::Entity EntityFactory::spawnItemPickup(inventory::Pickup pickup, const sf::Vector2f position,
                                               const std::optional<sf::Sprite>& icon, const sf::Color fallback) {
        auto& ecs = world->getECS();
        const auto entity = ecs.createEntity();
        auto& transform = ecs.addComponent<engine::ecs::Transform>(entity);
        transform.setPosition(position);
        engine::graphics::Drawable drawable;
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
        ecs.addComponent<engine::graphics::Drawable>(entity, std::move(drawable));
        // made again from what it holds (a saved run's); an unloading chunk keeps it whole
        saves::ItemSave held;
        if (pickup.spell) held.spell = saves::saveSpell(*pickup.spell);
        if (pickup.turret) held.turret = saves::saveTurret(*pickup.turret);
        ecs.addComponent<inventory::Pickup>(entity, std::move(pickup));
        ecs.addComponent<saves::HeldItem>(entity, saves::HeldItem{.item = std::move(held)});
        ecs.addComponent<engine::ecs::Recipe>(
            entity, engine::ecs::Recipe{.kind = std::string(world::recipe_kind::Item), .keepWhole = true});
        (void)world->getChunks().addMember(ecs, entity); // stored and saved with the chunk under it
        return entity;
    }

    engine::ecs::Entity EntityFactory::spawnScrap(const int value, const sf::Vector2f position, const float life) {
        auto& ecs = world->getECS();
        auto& random = engine::core::random();
        const auto entity = ecs.createEntity();
        // a little off the wreck, so it doesn't sit under a dropped spell
        ecs.addComponent<engine::ecs::Transform>(entity).setPosition(
            position + sf::Vector2f(random.uniform(-12.f, 12.f), random.uniform(-12.f, 12.f)));

        // a gold diamond, a bit bigger for more scrap
        const float radius = 5.f + std::min(static_cast<float>(value), 20.f) * 0.3f;
        sf::VertexArray diamond(sf::PrimitiveType::TriangleFan, 4);
        const sf::Vector2f corners[] = {{0.f, -radius}, {radius * 0.7f, 0.f}, {0.f, radius}, {-radius * 0.7f, 0.f}};
        const auto& look = game.getLook().pickups;
        for (std::size_t i = 0; i < 4; ++i) diamond[i] = sf::Vertex{corners[i], look.scrapColor};
        engine::graphics::Drawable drawable;
        drawable.vertices = std::move(diamond);
        drawable.glow = look.scrapGlow;
        ecs.addComponent<engine::graphics::Drawable>(entity, std::move(drawable));
        ecs.addComponent<inventory::Pickup>(entity,
                                             inventory::Pickup{.scrap = value, .lifeLeft = life, .magnetic = true});
        ecs.addComponent<engine::ecs::Recipe>(entity, engine::ecs::Recipe{.kind = std::string(world::recipe_kind::Scrap)});
        (void)world->getChunks().addMember(ecs, entity); // stored and saved with the chunk under it
        return entity;
    }
}
