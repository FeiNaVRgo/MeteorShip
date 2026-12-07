#ifndef METEORSHIP_SHOP_H
#define METEORSHIP_SHOP_H

// The shop between waves (F10): a few random spells and turrets, bought with the scrap
// enemies drop. This class only keeps the offers and the prices; ui::GameHud draws the
// panel and SceneMain hands out what was bought.

#include <cstddef>
#include <random>
#include <string>
#include <vector>

#include "engine/Utility/Random.h"

namespace ms::scene_logic {
    enum class ShopItemKind { Spell, Turret };

    struct ShopItem {
        ShopItemKind kind = ShopItemKind::Spell;
        std::string id;      // spell or turret definition id
        std::string name;    // shown in the panel
        int price = 0;       // JSON "price" in the spell or turret file
    };

    struct ShopOffer {
        ShopItem item;
        bool sold = false;
    };

    class Shop {
        std::vector<ShopItem> catalog;
        std::vector<ShopOffer> offers;
        int rerolls = 0;

        void rollOffers(engine::utility::Random::Engine& random);

    public:
        static constexpr std::size_t OfferCount = 3;
        static constexpr int RepairPrice = 20;
        static constexpr float RepairFraction = 0.3f; // of the hull's maximum
        static constexpr int FirstRerollPrice = 10;
        static constexpr int RerollPriceStep = 5;     // each reroll in one visit costs this much more

        // everything the shop can offer; items with a negative price are left out
        void setCatalog(std::vector<ShopItem> items);
        [[nodiscard]] bool empty() const { return catalog.empty(); }

        // a new visit: fresh offers, and the reroll price starts over
        void open(engine::utility::Random::Engine& random);
        [[nodiscard]] const std::vector<ShopOffer>& getOffers() const { return offers; }

        [[nodiscard]] bool canBuy(std::size_t index, int scrap) const;
        // marks the offer sold and takes its price; false (nothing changes) if it can't be bought
        bool buy(std::size_t index, int& scrap);

        [[nodiscard]] int rerollPrice() const { return FirstRerollPrice + rerolls * RerollPriceStep; }
        [[nodiscard]] int getRerolls() const { return rerolls; }
        // A saved run's visit: these offers, by kind and id, and that many rerolls so far.
        // Offers whose item the catalog no longer has are left out.
        void restore(const std::vector<ShopOffer>& saved, int rerollCount);
        // new offers in the same visit; false (nothing changes) if the scrap isn't enough
        bool reroll(int& scrap, engine::utility::Random::Engine& random);
    };
}

#endif //METEORSHIP_SHOP_H
