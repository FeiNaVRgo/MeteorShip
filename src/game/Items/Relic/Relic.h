#ifndef METEORSHIP_RELIC_H
#define METEORSHIP_RELIC_H

// A relic: an item that works just by being on the ship, for the rest of the run. It goes in no
// slot and can't be thrown out, and the ship takes only one of each. What it does is a trait
// (game/Ship/Traits.h): stats, abilities and hooks, as its file in assets/entities/relics says.

#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <SFML/Graphics/Sprite.hpp>

namespace ms::ship {
    struct Trait;
}

namespace ms::inventory {
    class Relic {
        std::string id;
        std::string name;
        std::string description;
        std::optional<sf::Sprite> icon;
        // the same for every copy: what happens to one during a run is on the ship (GivenTrait)
        std::shared_ptr<const ship::Trait> trait;

    public:
        Relic(std::string name, std::string description, std::optional<sf::Sprite> icon, std::shared_ptr<const ship::Trait> trait)
            : name(std::move(name)), description(std::move(description)), icon(std::move(icon)), trait(std::move(trait)) {}

        [[nodiscard]] const std::string& getId() const { return id; }
        void setId(std::string newId) { id = std::move(newId); }
        [[nodiscard]] const std::string& getName() const { return name; }
        [[nodiscard]] const std::string& getDescription() const { return description; }
        // nullptr without one
        [[nodiscard]] const sf::Sprite* getIcon() const { return icon ? &*icon : nullptr; }
        [[nodiscard]] const std::shared_ptr<const ship::Trait>& getTrait() const { return trait; }
    };
}

#endif //METEORSHIP_RELIC_H
