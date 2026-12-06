#ifndef METEORSHIP_GPUCHOICE_H
#define METEORSHIP_GPUCHOICE_H

// Which GPU OpenGL draws on. A laptop with two GPUs starts every program on the
// integrated one, and OpenGL has no call to pick another: the choice is made through
// environment variables read when the first OpenGL context is made. So preferGpu runs
// before the window exists. It asks the kernel which GPUs there are (/sys/class/drm, the
// same place switcheroo-control and the desktops' "Launch using Discrete Graphics Card"
// look) and, when a second GPU sits beside the one the system started on, sets the
// variables that send OpenGL to it:
//   NVIDIA's driver   __NV_PRIME_RENDER_OFFLOAD=1, __GLX_VENDOR_LIBRARY_NAME=nvidia
//   Mesa (AMD, Intel, nouveau)   DRI_PRIME=pci-<its PCI address>
// Variables the player set themselves are left alone. Linux only; on Windows the game
// exports NvOptimusEnablement and AmdPowerXpressRequestHighPerformance (main.cpp), which
// the drivers read instead.

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ms::engine::graphics {
    // A GPU as the kernel lists it: /sys/class/drm/cardN and its device
    struct GpuDevice {
        std::string card;        // "card0"
        std::string pciAddress;  // "0000:01:00.0"
        std::uint32_t vendor = 0; // PCI vendor id: 0x10de NVIDIA, 0x1002 AMD, 0x8086 Intel
        std::string driver;      // "nvidia", "amdgpu", "i915", ...; empty when none is bound
        bool bootVga = false;    // the one the system started on (on a laptop, the integrated one)

        // "NVIDIA", "AMD", "Intel" or the id in hex
        [[nodiscard]] std::string vendorName() const;
    };

    // Every GPU under `drm`, in card order; empty where there is no such folder.
    [[nodiscard]] std::vector<GpuDevice> listGpus(const std::filesystem::path& drm = "/sys/class/drm");

    // A GPU to draw on instead of the default one, and the environment that does it.
    struct GpuOffload {
        GpuDevice device;
        std::vector<std::pair<std::string, std::string>> environment;
    };

    // The GPU worth drawing on instead of the one the system started on: one that isn't
    // the boot GPU, with a driver it knows how to reach, NVIDIA or AMD before Intel. None
    // when there is a single GPU, the default can't be told, or no other one is reachable.
    [[nodiscard]] std::optional<GpuOffload> fasterGpu(const std::vector<GpuDevice>& gpus);

    // the variables that pick a GPU for OpenGL; any of them set means someone chose already
    inline constexpr const char* GpuVariables[] = {"DRI_PRIME", "__NV_PRIME_RENDER_OFFLOAD", "__GLX_VENDOR_LIBRARY_NAME"};

    // Makes OpenGL draw on fasterGpu() unless `fastest` is false or the player already set
    // one of GpuVariables. Call before any OpenGL context exists. Returns a line for the
    // log saying what it did (the log isn't open that early).
    [[nodiscard]] std::string preferGpu(bool fastest);
}

#endif //METEORSHIP_GPUCHOICE_H
