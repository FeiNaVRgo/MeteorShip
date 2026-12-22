#ifndef METEORSHIP_SHOP_H
#define METEORSHIP_SHOP_H

// The shop between waves (F10): a few spells and turrets (picked by the "shop" loot
// table when there is one), bought with the scrap enemies drop. This class only keeps the offers and the prices; screens::Ui draws the
// panel and SceneMain hands out what was bought.

#include <cstddef>
#include <functional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "engine/Core/Random.h"
#include "game/Inventory/ItemKind.h"

namespace ms::run {
    // (A saved run holds its offers as these, by their fields' names and the kind's number.)
    struct ShopItem {
        inventory::ItemKind kind = inventory::ItemKind::Spell;
        std::string id;      // its definition's
        std::string name;    // shown in the panel
        int price = 0;       // JSON "price" in its file
    };

    struct ShopOffer {
        ShopItem item;
        bool sold = false;
    };

    class Shop {
    public:
        // Picks up to `count` different items to offer (a loot table, see SceneMain). The shop
        // offers those it sells; when it sells none of them, it picks evenly from its catalog
        // instead.
        using Picker = std::function<std::vector<inventory::ItemRef>(std::size_t count)>;

    private:
        std::vector<ShopItem> catalog;
        std::vector<ShopOffer> offers;
        int rerolls = 0;
        float bargain = 1.f;
        Picker picker;
        inventory::ItemFilter available;
        [[nodiscard]] bool offerable(const ShopItem& item) const { return !available || available(item.kind, item.id); }
        // what the catalog has of it, or nullptr when the shop doesn't sell it
        [[nodiscard]] const ShopItem* find(inventory::ItemKind kind, std::string_view id) const;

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
        // what may be offered (not locked in the save file); without it, everything in the catalog
        void setAvailable(inventory::ItemFilter offerable) { available = std::move(offerable); }
        [[nodiscard]] bool empty() const { return catalog.empty(); }

        // a new visit: fresh offers, and the reroll price starts over
        void open(engine::core::Random::Engine& random);
        [[nodiscard]] const std::vector<ShopOffer>& getOffers() const { return offers; }

        [[nodiscard]] bool canBuy(std::size_t index, int scrap) const;
        // marks the offer sold and takes its price; false (nothing changes) if it can't be bought
        bool buy(std::size_t index, int& scrap);

        // What it asks for something of that price. A ship with a bargain (ShipStats) pays less: 10%
        // at 1.1, and never less than a fifth.
        [[nodiscard]] int asking(int price) const;
        void setBargain(const float value) { bargain = value; }

        [[nodiscard]] int rerollPrice() const { return asking(FirstRerollPrice + rerolls * RerollPriceStep); }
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
