#ifndef METEORSHIP_SHOP_H
#define METEORSHIP_SHOP_H

// The shop between waves (F10): a few spells and turrets (picked by the "shop" loot
// table when there is one), bought with the scrap enemies drop. This class only keeps the offers and the prices; screens::Ui draws the
// panel and SceneMain hands out what was bought.

#include <cstddef>
#include <functional>
#include <random>
#include <string>
#include <utility>
#include <vector>

#include "engine/Core/Random.h"

namespace ms::run {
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
    public:
        // Picks up to `count` different items to offer, by kind and id (a loot table, see
        // SceneMain). The shop offers those it sells; when it sells none of them, it picks
        // evenly from its catalog instead.
        using Picker = std::function<std::vector<std::pair<ShopItemKind, std::string>>(std::size_t count)>;
        // whether an item may be offered (not locked in the save file)
        using Available = std::function<bool(ShopItemKind kind, const std::string& id)>;

    private:
        std::vector<ShopItem> catalog;
        std::vector<ShopOffer> offers;
        int rerolls = 0;
        Picker picker;
        Available available;
        [[nodiscard]] bool offerable(const ShopItem& item) const { return !available || available(item.kind, item.id); }

        void rollOffers(engine::core::Random::Engine& random);

    public:
        static constexpr std::size_t OfferCount = 3;
        static constexpr int RepairPrice = 20;
        static constexpr float RepairFraction = 0.3f; // of the hull's maximum
        static constexpr int FirstRerollPrice = 10;
        static constexpr int RerollPriceStep = 5;     // each reroll in one visit costs this much more

        // everything the shop can offer; items with a negative price are left out
        void setCatalog(std::vector<ShopItem> items);
        // how offers are picked; without one, evenly from the whole catalog
        void setPicker(Picker offerPicker) { picker = std::move(offerPicker); }
        // what may be offered; without it, everything in the catalog
        void setAvailable(Available offerable) { available = std::move(offerable); }
        [[nodiscard]] bool empty() const { return catalog.empty(); }

        // a new visit: fresh offers, and the reroll price starts over
        void open(engine::core::Random::Engine& random);
        [[nodiscard]] const std::vector<ShopOffer>& getOffers() const { return offers; }

        [[nodiscard]] bool canBuy(std::size_t index, int scrap) const;
        // marks the offer sold and takes its price; false (nothing changes) if it can't be bought
        bool buy(std::size_t index, int& scrap);

        [[nodiscard]] int rerollPrice() const { return FirstRerollPrice + rerolls * RerollPriceStep; }
        [[nodiscard]] int getRerolls() const { return rerolls; }

        // what a saved run keeps of the visit
        struct State {
            std::vector<ShopOffer> offers;
            int rerolls = 0; // so far
        };
        [[nodiscard]] State state() const { return {.offers = offers, .rerolls = rerolls}; }
        // A saved run's visit: its offers, by kind and id (with today's name and price),
        // and its rerolls. Offers whose item the catalog no longer has are left out.
        void restore(const State& saved);
        // new offers in the same visit; false (nothing changes) if the scrap isn't enough
        bool reroll(int& scrap, engine::core::Random::Engine& random);
    };
}

#endif //METEORSHIP_SHOP_H
