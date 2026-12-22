#include "game/Run/Shop.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace ms::run {
    void Shop::setCatalog(std::vector<ShopItem> items) {
        std::erase_if(items, [](const ShopItem& item) { return item.price < 0; });
        catalog = std::move(items);
        offers.clear();
        rerolls = 0;
    }

    const ShopItem* Shop::find(const inventory::ItemKind kind, const std::string_view id) const {
        const auto found = std::ranges::find_if(catalog, [&](const ShopItem& item) { return item.kind == kind && item.id == id; });
        return found == catalog.end() ? nullptr : &*found;
    }

    void Shop::rollOffers(engine::core::Random::Engine& random) {
        offers.clear();
        if (picker) {
            // what the picker chose that the shop sells, each once
            for (const auto& [kind, id] : picker(OfferCount)) {
                const auto* item = find(kind, id);
                const bool offered = std::ranges::any_of(offers, [&](const ShopOffer& offer) {
                    return offer.item.kind == kind && offer.item.id == id;
                });
                if (item && !offered && offerable(*item) && offers.size() < OfferCount) offers.push_back({*item, false});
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

    void Shop::open(engine::core::Random::Engine& random) {
        rerolls = 0;
        rollOffers(random);
    }

    void Shop::restore(const State& saved) {
        offers.clear();
        for (const auto& [item, sold] : saved.offers) {
            // today's name and price, in case the file changed since
            if (const auto* known = find(item.kind, item.id)) offers.push_back({*known, sold});
        }
        rerolls = std::max(0, saved.rerolls);
    }

    int Shop::asking(const int price) const {
        if (price <= 0) return price;
        const float share = std::clamp(2.f - bargain, 0.2f, 2.f);
        return std::max(1, static_cast<int>(std::lround(static_cast<float>(price) * share)));
    }

    bool Shop::canBuy(const std::size_t index, const int scrap) const {
        return index < offers.size() && !offers[index].sold && scrap >= asking(offers[index].item.price);
    }

    bool Shop::buy(const std::size_t index, int& scrap) {
        if (!canBuy(index, scrap)) return false;
        scrap -= asking(offers[index].item.price);
        offers[index].sold = true;
        return true;
    }

    bool Shop::reroll(int& scrap, engine::core::Random::Engine& random) {
        const int price = rerollPrice();
        if (scrap < price || catalog.empty()) return false;
        scrap -= price;
        ++rerolls;
        rollOffers(random);
        return true;
    }
}
