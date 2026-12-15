#ifndef METEORSHIP_OPENCLCOLLISIONDETECTOR_H
#define METEORSHIP_OPENCLCOLLISIONDETECTOR_H

#include <array>
#include <cstddef>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <SFML/System/Vector2.hpp>

namespace ms::engine::physics {
    // Two world-space triangles to test with SAT. Laid out as 12 floats in a row,
    // which is what the kernel reads, so a list of these is uploaded as is.
    struct SatTrianglePair {
        std::array<sf::Vector2f, 3> first;
        std::array<sf::Vector2f, 3> second;
    };

    // Same meaning as collision_geometry::intersectConvex: the normal points from
    // `first` towards `second`, and penetration is the smallest overlap.
    struct SatContact {
        bool intersects{};
        sf::Vector2f normal{};
        float penetration{};
    };

    // Runs the SAT triangle test (detect_collision.cl next to it, built into the engine) on an OpenCL device.
    // Starts on the CPU path; call useBackend / selectDevice to switch. If anything fails
    // (no OpenCL, driver error, kernel build error) it logs once and stays on the CPU path,
    // and detect returns false so the caller runs the CPU test instead.
    // Built without OpenCL (METEORSHIP_HAS_OPENCL undefined) it lists no devices.
    class OpenCLCollisionDetector {
        class Impl;
        std::unique_ptr<Impl> impl;
        std::size_t minimumPairs = 4096;

    public:
        // gpuOnly = false also lists CPU OpenCL runtimes (the CPU/GPU comparison test uses it)
        explicit OpenCLCollisionDetector(bool gpuOnly = true);
        ~OpenCLCollisionDetector();

        OpenCLCollisionDetector(const OpenCLCollisionDetector&) = delete;
        OpenCLCollisionDetector& operator=(const OpenCLCollisionDetector&) = delete;

        [[nodiscard]] static bool builtWithOpenCL();

        // the OpenCL devices found at startup (the list is read once)
        [[nodiscard]] const std::vector<std::string>& getAvailableDeviceNames() const;

        // true when the device is ready; on failure the CPU path is used
        bool selectDevice(std::size_t index);
        void useCpu();

        // the settings value: "cpu", "auto" (first device), or a device name.
        // Returns true if a device is in use afterwards.
        bool useBackend(std::string_view backend);

        [[nodiscard]] bool isActive() const;
        // the device in use, or "CPU"
        [[nodiscard]] std::string activeName() const;
        // the device index in getAvailableDeviceNames, or -1 on the CPU path
        [[nodiscard]] int activeIndex() const;

        // Batches smaller than this stay on the CPU: one triangle test takes tens of
        // nanoseconds there, while a trip to the GPU and back takes about a tenth of a
        // millisecond. Settings collision.gpu_min_pairs; 0 sends every batch to the device.
        void setMinimumPairs(std::size_t pairs) { minimumPairs = pairs; }
        [[nodiscard]] std::size_t getMinimumPairs() const { return minimumPairs; }

        // Tests every pair on the device and writes one contact per pair.
        // Returns false (contacts untouched) when no device is in use or the device failed;
        // after a failure the detector stays on the CPU path.
        bool detect(std::span<const SatTrianglePair> trianglePairs, std::vector<SatContact>& contacts);
    };
}

#endif //METEORSHIP_OPENCLCOLLISIONDETECTOR_H
