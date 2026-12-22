#include "game/Items/ItemTypes.h"

#include <array>

namespace ms::items {
    const KindInfo& infoOf(const ItemKind kind) {
        static constexpr auto Infos = []<typename... Ts>(engine::core::TypeList<Ts...>) {
            return std::array{ItemType<Ts>::info...};
        }(ItemTypes{});
        return Infos[static_cast<std::size_t>(kind)];
    }

    inventory::ItemInfo describe(const inventory::Item& item) {
        return item.visit([](const auto& held) { return describe(held); });
    }

    std::vector<inventory::ItemRef> refsIn(const inventory::Item& item) {
        return item.visit([](const auto& held) { return refsIn(held); });
    }
}
