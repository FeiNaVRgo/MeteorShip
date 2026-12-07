#include "game/SceneLogic/Shop.h"

#include <algorithm>
#include <numeric>
#include <utility>

namespace ms::scene_logic {
    void Shop::setCatalog(std::vector<ShopItem> items) {
        std::erase_if(items, [](const ShopItem& item) { return item.price < 0; });
        catalog = std::move(items);
        offers.clear();
        rerolls = 0;
    }

    void Shop::rollOffers(engine::utility::Random::Engine& random) {
        offers.clear();
        if (picker) {
            // what the picker chose that the shop sells, each once
            for (const auto& [kind, id] : picker(OfferCount)) {
                const auto item = std::ranges::find_if(catalog, [&](const ShopItem& known) {
                    return known.kind == kind && known.id == id;
                });
                const bool offered = std::ranges::any_of(offers, [&](const ShopOffer& offer) {
                    return offer.item.kind == kind && offer.item.id == id;
                });
                if (item != catalog.end() && !offered && offerable(*item) && offers.size() < OfferCount) {
                    offers.push_back({*item, false});
                }
            }
            if (!offers.empty()) return;
        }
        // different items in every offer, as long as the catalog has enough
        std::vector<std::size_t> order(catalog.size());
        std::iota(order.begin(), order.end(), std::size_t{0});
        std::ranges::shuffle(order, random);
        offers.clear();
        for (const std::size_t index : order) {
            if (offers.size() >= OfferCount) break;
            if (offerable(catalog[index])) offers.push_back({catalog[index], false});
        }
    }

    void Shop::open(engine::utility::Random::Engine& random) {
        rerolls = 0;
        rollOffers(random);
    }

    void Shop::restore(const std::vector<ShopOffer>& saved, const int rerollCount) {
        offers.clear();
        for (const auto& [item, sold] : saved) {
            const auto found = std::ranges::find_if(catalog, [&](const ShopItem& known) {
                return known.kind == item.kind && known.id == item.id;
            });
            // today's name and price, in case the file changed since
            if (found != catalog.end()) offers.push_back({*found, sold});
        }
        rerolls = std::max(0, rerollCount);
    }

    bool Shop::canBuy(const std::size_t index, const int scrap) const {
        return index < offers.size() && !offers[index].sold && scrap >= offers[index].item.price;
    }

    bool Shop::buy(const std::size_t index, int& scrap) {
        if (!canBuy(index, scrap)) return false;
        scrap -= offers[index].item.price;
        offers[index].sold = true;
        return true;
    }

    bool Shop::reroll(int& scrap, engine::utility::Random::Engine& random) {
        const int price = rerollPrice();
        if (scrap < price || catalog.empty()) return false;
        scrap -= price;
        ++rerolls;
        rollOffers(random);
        return true;
    }
}
