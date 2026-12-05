// The SAT triangle test: the CPU version (collision_geometry::intersectConvex) on known
// shapes, and every OpenCL device against the CPU on random triangles. The OpenCL test
// is skipped when the build has no OpenCL or no device is found.

#include <array>
#include <cmath>
#include <cstdio>
#include <random>
#include <span>
#include <vector>

#include "TestFramework.h"
#include "engine/Systems/Physics/CollisionGeometry.h"
#include "engine/Systems/Physics/OpenCLCollisionDetector.h"
#include "engine/Utility/DataPath.h"

namespace {
    using ms::engine::systems::SatContact;
    using ms::engine::systems::SatTrianglePair;
    namespace geometry = ms::engine::systems::collision_geometry;

    SatContact cpuContact(const SatTrianglePair& pair) {
        const auto contact = geometry::intersectConvex(
            std::span<const sf::Vector2f>(pair.first), std::span<const sf::Vector2f>(pair.second));
        return contact ? SatContact{true, contact->normal, contact->penetration} : SatContact{};
    }

    float dot(const sf::Vector2f a, const sf::Vector2f b) { return a.x * b.x + a.y * b.y; }

    std::vector<SatTrianglePair> randomPairs(const std::size_t count) {
        std::mt19937 random(1234);
        std::uniform_real_distribution<float> centre(-25.f, 25.f);
        std::uniform_real_distribution<float> size(2.f, 30.f);
        std::uniform_real_distribution<float> angle(0.f, 6.2831853f);
        const auto triangle = [&] {
            const sf::Vector2f c{centre(random), centre(random)};
            std::array<sf::Vector2f, 3> points;
            for (auto& point : points) {
                const float a = angle(random);
                const float r = size(random);
                point = {c.x + r * std::cos(a), c.y + r * std::sin(a)};
            }
            return points;
        };
        std::vector<SatTrianglePair> pairs;
        pairs.reserve(count);
        for (std::size_t i = 0; i < count; ++i) pairs.push_back({triangle(), triangle()});
        return pairs;
    }
}

TEST(sat_detects_overlap_and_separation) {
    const SatTrianglePair apart{{{{0.f, 0.f}, {10.f, 0.f}, {0.f, 10.f}}},
                                {{{20.f, 0.f}, {30.f, 0.f}, {20.f, 10.f}}}};
    CHECK(!cpuContact(apart).intersects);

    // the second triangle is the first moved 8 to the right: 2 units of overlap along x
    const SatTrianglePair overlapping{{{{0.f, 0.f}, {10.f, 0.f}, {0.f, 10.f}}},
                                      {{{8.f, 0.f}, {18.f, 0.f}, {8.f, 10.f}}}};
    const auto contact = cpuContact(overlapping);
    CHECK(contact.intersects);
    CHECK(contact.penetration > 0.f && contact.penetration < 2.f);
    // the normal points from the first triangle towards the second
    CHECK(contact.normal.x > 0.f);
    CHECK(std::abs(std::hypot(contact.normal.x, contact.normal.y) - 1.f) < 1e-4f);
}

TEST(opencl_matches_cpu_on_random_triangles) {
    if (!ms::engine::systems::OpenCLCollisionDetector::builtWithOpenCL()) {
        std::printf("  skipped: built without OpenCL\n");
        return;
    }
    ms::engine::utility::initDataRoot();
    // any OpenCL device, so a CPU runtime is tested too when there is no GPU
    ms::engine::systems::OpenCLCollisionDetector detector(false);
    const auto& devices = detector.getAvailableDeviceNames();
    if (devices.empty()) {
        std::printf("  skipped: no OpenCL device\n");
        return;
    }

    const auto pairs = randomPairs(20000);
    std::vector<SatContact> expected;
    std::size_t hits = 0;
    for (const auto& pair : pairs) {
        expected.push_back(cpuContact(pair));
        if (expected.back().intersects) ++hits;
    }
    CHECK(hits > pairs.size() / 10 && hits < pairs.size() * 9 / 10);

    for (std::size_t device = 0; device < devices.size(); ++device) {
        const bool selected = detector.selectDevice(device);
        CHECK(selected);
        if (!selected) continue;
        std::vector<SatContact> actual;
        // twice, so the second call reuses the device buffers
        for (int run = 0; run < 2; ++run) {
            actual.clear();
            CHECK(detector.detect(pairs, actual));
            CHECK(actual.size() == pairs.size());
            if (actual.size() != pairs.size()) break;

            std::size_t mismatches = 0;
            std::size_t borderline = 0;
            for (std::size_t i = 0; i < pairs.size(); ++i) {
                const auto& cpu = expected[i];
                const auto& gpu = actual[i];
                if (cpu.intersects != gpu.intersects) {
                    // only allowed when the triangles barely touch (float rounding)
                    const float depth = cpu.intersects ? cpu.penetration : gpu.penetration;
                    if (depth < 1e-3f) ++borderline; else ++mismatches;
                    continue;
                }
                if (!cpu.intersects) continue;
                const float tolerance = 1e-3f * (1.f + cpu.penetration);
                if (std::abs(cpu.penetration - gpu.penetration) > tolerance) {
                    ++mismatches;
                } else if (dot(cpu.normal, gpu.normal) < 0.999f) {
                    // two axes with the same overlap: either is right
                    ++borderline;
                }
            }
            std::printf("  %s: %zu pairs, %zu hits, %zu borderline, %zu wrong\n",
                        devices[device].c_str(), pairs.size(), hits, borderline, mismatches);
            CHECK(mismatches == 0);
            CHECK(borderline < pairs.size() / 1000 + 1);
        }
    }

    // a small batch and an empty one also work
    const std::vector<SatTrianglePair> few(pairs.begin(), pairs.begin() + 3);
    std::vector<SatContact> fewContacts;
    CHECK(detector.detect(few, fewContacts));
    CHECK(fewContacts.size() == 3);
    std::vector<SatContact> none{SatContact{}};
    CHECK(detector.detect(std::span<const SatTrianglePair>{}, none));
    CHECK(none.empty());

    detector.useCpu();
    CHECK(!detector.isActive());
    CHECK(!detector.detect(few, fewContacts));
}
