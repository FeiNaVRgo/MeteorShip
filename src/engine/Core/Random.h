#ifndef METEORSHIP_RANDOM_H
#define METEORSHIP_RANDOM_H

// The game's one source of randomness (L12). Spawns, drops, the shop, turret deck
// shuffles and Lua's math.random all draw from it, and every run logs its seed, so a
// bug report with the seed (settings.json gameplay.seed) plays the same rolls again.
// Sound pitch jitter and the starfield keep their own generators: they don't change
// what happens in a run.

#include <cstdint>
#include <memory>
#include <random>
#include <ranges>
#include <type_traits>

namespace ms::engine::core {
    class Random {
    public:
        using Engine = std::mt19937_64;

        explicit Random(const std::uint64_t seed = freshSeed()) : engine_(seed), seed_(seed) {}

        // a new seed from the operating system
        [[nodiscard]] static std::uint64_t freshSeed() {
            std::random_device device;
            return (static_cast<std::uint64_t>(device()) << 32) ^ device();
        }

        void reseed(const std::uint64_t seed) {
            seed_ = seed;
            engine_.seed(seed);
        }
        [[nodiscard]] std::uint64_t seed() const { return seed_; }
        [[nodiscard]] Engine& engine() { return engine_; }

        // in [min, max)
        float uniform(const float min = 0.f, const float max = 1.f) {
            return std::uniform_real_distribution<float>(min, max)(engine_);
        }
        // in [min, max], both included
        template<typename Integer>
        Integer integer(const Integer min, const Integer max) {
            return std::uniform_int_distribution<Integer>(min, max)(engine_);
        }
        bool chance(const float probability) { return uniform() < probability; }

        // One of `items`, as likely as weightOf(item) is against the others' (0 or less: never).
        // Returns a pointer to it, or nullptr, with nothing drawn, when none has a weight.
        template<std::ranges::forward_range Items, typename WeightOf>
            requires std::ranges::borrowed_range<Items> && std::is_lvalue_reference_v<std::ranges::range_reference_t<Items>>
        [[nodiscard]] auto pickWeighted(Items&& items, const WeightOf& weightOf)
            -> std::add_pointer_t<std::ranges::range_reference_t<Items>> {
            float total = 0.f;
            for (const auto& item : items) {
                if (const float weight = weightOf(item); weight > 0.f) total += weight;
            }
            if (total <= 0.f) return nullptr;
            float roll = uniform(0.f, total);
            std::add_pointer_t<std::ranges::range_reference_t<Items>> last = nullptr;
            for (auto& item : items) {
                const float weight = weightOf(item);
                if (weight <= 0.f) continue;
                last = std::addressof(item);
                if (roll < weight) break;
                roll -= weight;
            }
            return last; // the last one with a weight, when rounding left a bit of the roll over
        }

        // puts back a stream saved earlier (engine() and seed())
        void restore(const Engine& engine, const std::uint64_t seed) {
            engine_ = engine;
            seed_ = seed;
        }

    private:
        Engine engine_;
        std::uint64_t seed_;
    };

    inline Random& random() {
        static Random instance;
        return instance;
    }

    // While it lives, `random` draws from a stream of its own started from `seed`;
    // afterwards it goes on exactly where it left off. Chunk generation runs inside one,
    // so what a chunk holds depends only on the run seed and the chunk, and visiting
    // chunks in a different order doesn't change the run's other rolls.
    class ScopedRandomStream {
        Random& target;
        Random::Engine savedEngine;
        std::uint64_t savedSeed;

    public:
        ScopedRandomStream(Random& target, const std::uint64_t seed)
            : target(target), savedEngine(target.engine()), savedSeed(target.seed()) {
            target.reseed(seed);
        }
        ~ScopedRandomStream() { target.restore(savedEngine, savedSeed); }

        ScopedRandomStream(const ScopedRandomStream&) = delete;
        ScopedRandomStream& operator=(const ScopedRandomStream&) = delete;
    };
}

#endif //METEORSHIP_RANDOM_H
