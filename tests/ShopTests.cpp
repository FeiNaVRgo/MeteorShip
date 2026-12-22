#include <random>
#include <set>
#include <string>

#include "TestFramework.h"
#include "game/Run/Shop.h"

using ms::run::Shop;
using ms::run::ShopItem;
using ms::inventory::ItemKind;

namespace {
    Shop shopWith(const int itemCount) {
        Shop shop;
        std::vector<ShopItem> items;
        for (int i = 0; i < itemCount; ++i) {
            items.push_back({ItemKind::Spell, "item" + std::to_string(i), "Item", 10 + i});
        }
        shop.setCatalog(std::move(items));
        return shop;
    }
}

TEST(shop_offers_different_items) {
    std::mt19937_64 random(7);
    auto shop = shopWith(6);
    for (int visit = 0; visit < 50; ++visit) {
        shop.open(random);
        CHECK(shop.getOffers().size() == Shop::OfferCount);
        std::set<std::string> ids;
        for (const auto& offer : shop.getOffers()) ids.insert(offer.item.id);
        CHECK(ids.size() == Shop::OfferCount);
    }

    // a catalog smaller than the offer count offers each item once
    auto small = shopWith(2);
    small.open(random);
    CHECK(small.getOffers().size() == 2);
    CHECK(small.getOffers()[0].item.id != small.getOffers()[1].item.id);

    Shop empty;
    empty.setCatalog({});
    CHECK(empty.empty());
    empty.open(random);
    CHECK(empty.getOffers().empty());
}

TEST(shop_buying_takes_scrap_once) {
    std::mt19937_64 random(3);
    auto shop = shopWith(3);
    shop.open(random);
    const int price = shop.getOffers()[0].item.price;

    int scrap = price - 1;
    CHECK(!shop.canBuy(0, scrap));
    CHECK(!shop.buy(0, scrap));
    CHECK(scrap == price - 1);

    scrap = price + 5;
    CHECK(shop.buy(0, scrap));
    CHECK(scrap == 5);
    CHECK(shop.getOffers()[0].sold);
    // sold out: a second purchase does nothing
    scrap = 1000;
    CHECK(!shop.buy(0, scrap));
    CHECK(scrap == 1000);
    CHECK(!shop.buy(Shop::OfferCount, scrap));
}

TEST(shop_reroll_gets_dearer_within_a_visit) {
    std::mt19937_64 random(11);
    auto shop = shopWith(5);
    shop.open(random);
    int scrap = Shop::FirstRerollPrice + Shop::FirstRerollPrice + Shop::RerollPriceStep;
    CHECK(shop.rerollPrice() == Shop::FirstRerollPrice);
    CHECK(shop.reroll(scrap, random));
    CHECK(shop.rerollPrice() == Shop::FirstRerollPrice + Shop::RerollPriceStep);
    CHECK(shop.reroll(scrap, random));
    CHECK(scrap == 0);
    CHECK(!shop.reroll(scrap, random));
    // rerolled offers are unsold again
    for (const auto& offer : shop.getOffers()) CHECK(!offer.sold);
    // the next visit starts at the first price
    shop.open(random);
    CHECK(shop.rerollPrice() == Shop::FirstRerollPrice);
}

TEST(shop_leaves_out_negative_prices) {
    Shop shop;
    shop.setCatalog({{ItemKind::Spell, "free", "Free", 0},
                     {ItemKind::Turret, "hidden", "Hidden", -1}});
    std::mt19937_64 random(1);
    shop.open(random);
    CHECK(shop.getOffers().size() == 1);
    CHECK(shop.getOffers()[0].item.id == "free");
}

TEST(a_bargain_makes_everything_in_the_shop_cheaper) {
    std::mt19937_64 random(3);
    auto shop = shopWith(1); // for 10
    shop.open(random);
    shop.setBargain(1.2f);
    CHECK(shop.asking(100) == 80 && shop.asking(0) == 0 && shop.asking(1) == 1);
    CHECK(shop.rerollPrice() == 8);
    CHECK(!shop.canBuy(0, 7) && shop.canBuy(0, 8));
    int scrap = 20;
    CHECK(shop.buy(0, scrap) && scrap == 12);
    CHECK(shop.reroll(scrap, random) && scrap == 4);
    // never for nothing, however good it is; and a bad one costs more
    shop.setBargain(9.f);
    CHECK(shop.asking(100) == 20);
    shop.setBargain(0.9f);
    CHECK(shop.asking(100) == 110);
}
