#ifndef METEORSHIP_RANDOM_H
#define METEORSHIP_RANDOM_H

// The game's one source of randomness (L12). Spawns, drops, the shop, turret deck
// shuffles and Lua's math.random all draw from it, and every run logs its seed, so a
// bug report with the seed (settings.json gameplay.seed) plays the same rolls again.
// Sound pitch jitter and the starfield keep their own generators: they don't change
// what happens in a run.

#include <cstdint>
#include <random>

namespace ms::engine::utility {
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
