#ifndef METEORSHIP_SHAREDLIST_H
#define METEORSHIP_SHAREDLIST_H

#include <cstddef>
#include <memory>
#include <utility>
#include <vector>

namespace ms::engine::utility {
    // A read-only list shared by every copy. Copying it copies one pointer instead of
    // the elements (every projectile of one cast shares its spell tree, M9).
    // push_back makes a new list, so other copies keep the old one.
    template<typename T>
    class SharedList {
        std::shared_ptr<const std::vector<T>> items;

        static const std::vector<T>& none() {
            static const std::vector<T> empty;
            return empty;
        }

    public:
        using value_type = T;

        SharedList() = default;
        explicit SharedList(std::vector<T> values)
            : items(values.empty() ? nullptr : std::make_shared<const std::vector<T>>(std::move(values))) {}

        [[nodiscard]] const std::vector<T>& all() const { return items ? *items : none(); }
        [[nodiscard]] std::size_t size() const { return items ? items->size() : 0; }
        [[nodiscard]] bool empty() const { return size() == 0; }
        const T& operator[](const std::size_t index) const { return all()[index]; }
        [[nodiscard]] auto begin() const { return all().begin(); }
        [[nodiscard]] auto end() const { return all().end(); }

        void push_back(T value) {
            std::vector<T> copy = all();
            copy.push_back(std::move(value));
            *this = SharedList(std::move(copy));
        }
    };
}

#endif //METEORSHIP_SHAREDLIST_H
