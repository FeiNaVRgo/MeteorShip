#ifndef METEORSHIP_GPUCHOICE_H
#define METEORSHIP_GPUCHOICE_H

// Which GPU OpenGL draws on. A laptop with two GPUs starts every program on the
// integrated one, and OpenGL has no call to pick another: the choice is made through
// environment variables read when the first OpenGL context is made. So chooseGpu runs
// before the window exists. It asks the kernel which GPUs there are (/sys/class/drm, the
// same place switcheroo-control and the desktops' "Launch using Discrete Graphics Card"
// look), puts them in order, fastest first, and sends OpenGL to the one the settings name,
// or else the fastest:
//   the GPU the system started on   nothing to set
//   another, NVIDIA's driver        __NV_PRIME_RENDER_OFFLOAD=1, __GLX_VENDOR_LIBRARY_NAME=nvidia
//   another, Mesa (AMD, Intel...)   DRI_PRIME=pci-<its PCI address>, __GLX_VENDOR_LIBRARY_NAME=mesa
// Variables the player set themselves are left alone. Linux only; on Windows the game
// exports NvOptimusEnablement and AmdPowerXpressRequestHighPerformance (main.cpp), which
// the drivers read instead.

#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace ms::engine::graphics {
    // A GPU as the kernel lists it: /sys/class/drm/cardN and its device
    struct GpuDevice {
        std::string card;         // "card0"
        std::string pciAddress;   // "0000:01:00.0"
        std::uint32_t vendor = 0; // PCI vendor id: 0x10de NVIDIA, 0x1002 AMD, 0x8086 Intel
        std::string driver;       // "nvidia", "amdgpu", "i915", ...; empty when none is bound
        bool bootVga = false;     // the one the system started on (on a laptop, the integrated one)
        std::uint32_t device = 0; // PCI device id, for its name
        std::uint64_t vram = 0;   // bytes of its own memory, where the kernel says (amdgpu); 0 unknown
        std::string name;         // "NVIDIA GeForce RTX 3060 Laptop GPU" (see GpuNameSources)

        // "NVIDIA", "AMD", "Intel" or the id in hex
        [[nodiscard]] std::string vendorName() const;
    };

    // Where GPU names come from, best first: NVIDIA's driver says its cards' names
    // (<nvidia>/<PCI address>/information, "Model:"); the others come from the PCI id
    // list lspci reads too ("[UHD Graphics]" from "CometLake-H GT2 [UHD Graphics]").
    // Without either, a GPU is called by its vendor and address.
    struct GpuNameSources {
        std::filesystem::path nvidia = "/proc/driver/nvidia/gpus";
        std::vector<std::filesystem::path> pciIds = {"/usr/share/hwdata/pci.ids", "/usr/share/misc/pci.ids",
                                                     "/usr/share/pci.ids"};
    };

    // Every GPU under `drm`, named, in card order; empty where there is no such folder.
    [[nodiscard]] std::vector<GpuDevice> listGpus(const std::filesystem::path& drm = "/sys/class/drm",
                                                  const GpuNameSources& names = {});

    // How fast it likely draws, to put GPUs in order: 3 a card of its own (NVIDIA, an AMD
    // one with 2 GiB of memory or more), 2 one that may be (AMD without a memory size, Intel
    // Arc), 1 built into the processor.
    [[nodiscard]] int speedRank(const GpuDevice& gpu);

    // The GPUs OpenGL can be sent to, fastest first: the one the system started on and
    // every other one with a driver that can be reached; among equally fast ones the one the
    // system started on comes first, as nothing needs changing for it. Empty when none of
    // them is the boot GPU, as then there is no telling where OpenGL would go anyway.
    [[nodiscard]] std::vector<GpuDevice> drawableGpus(const std::vector<GpuDevice>& gpus);

    // The variables that send OpenGL to `gpu`; none for the GPU the system started on.
    [[nodiscard]] std::vector<std::pair<std::string, std::string>> offloadEnvironment(const GpuDevice& gpu);

    // The GPU `setting` names (its PCI address; "system" the boot GPU) among `drawable`,
    // else the fastest, the first; nullptr when there are none.
    [[nodiscard]] const GpuDevice* resolveGpu(const std::vector<GpuDevice>& drawable, const std::string& setting);

    // the variables that pick a GPU for OpenGL; any of them set means someone chose already
    inline constexpr const char* GpuVariables[] = {"DRI_PRIME", "__NV_PRIME_RENDER_OFFLOAD", "__GLX_VENDOR_LIBRARY_NAME"};

    // What chooseGpu found and did.
    struct GpuSetup {
        std::vector<GpuDevice> gpus; // drawableGpus(), fastest first; empty when unknown (not Linux)
        std::string chosen;          // the PCI address of the GPU OpenGL was sent to; "" when the player's own variables decide
        std::string summary;         // a line for the log, which isn't open that early
    };

    // Sends OpenGL to the GPU `setting` names (a PCI address), or the fastest when it names
    // none here ("fastest"), unless the player set one of GpuVariables. Call before any
    // OpenGL context exists.
    [[nodiscard]] GpuSetup chooseGpu(const std::string& setting);
}

#endif //METEORSHIP_GPUCHOICE_H
