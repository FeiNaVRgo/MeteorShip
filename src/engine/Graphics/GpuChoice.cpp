#include "engine/Graphics/GpuChoice.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <format>
#include <fstream>
#include <system_error>

namespace ms::engine::graphics {
    namespace {
        constexpr std::uint32_t Nvidia = 0x10de;
        constexpr std::uint32_t Amd = 0x1002;
        constexpr std::uint32_t Intel = 0x8086;

        // the first word of a small sysfs file, or "" when it can't be read
        std::string readWord(const std::filesystem::path& path) {
            std::ifstream file(path);
            std::string word;
            if (file) file >> word;
            return word;
        }

        // "card12" -> 12; nullopt for anything else ("card0-eDP-1" is a connector, "renderD128" a render node)
        std::optional<int> cardNumber(const std::string& name) {
            if (name.size() <= 4 || !name.starts_with("card")) return std::nullopt;
            if (!std::all_of(name.begin() + 4, name.end(), [](const unsigned char c) { return std::isdigit(c) != 0; })) {
                return std::nullopt;
            }
            return std::stoi(name.substr(4));
        }

        // the drivers that render through Mesa, which DRI_PRIME steers
        bool mesaDriver(const std::string& driver) {
            return driver == "amdgpu" || driver == "radeon" || driver == "i915" || driver == "xe" || driver == "nouveau";
        }

        // NVIDIA and AMD cards first: an Intel GPU beside another is usually the slower one
        int vendorRank(const std::uint32_t vendor) {
            return vendor == Nvidia || vendor == Amd ? 0 : 1;
        }
    }

    std::string GpuDevice::vendorName() const {
        switch (vendor) {
            case Nvidia: return "NVIDIA";
            case Amd: return "AMD";
            case Intel: return "Intel";
            default: return std::format("{:#06x}", vendor);
        }
    }

    std::vector<GpuDevice> listGpus(const std::filesystem::path& drm) {
        std::vector<std::pair<int, GpuDevice>> found;
        std::error_code error;
        for (auto it = std::filesystem::directory_iterator(drm, error);
             !error && it != std::filesystem::directory_iterator(); it.increment(error)) {
            const std::string name = it->path().filename().string();
            const auto number = cardNumber(name);
            if (!number) continue;
            const auto device = it->path() / "device";
            std::error_code missing;
            // the device folder is named after its PCI address
            const auto real = std::filesystem::canonical(device, missing);
            if (missing) continue;
            GpuDevice gpu{.card = name, .pciAddress = real.filename().string()};
            const std::string vendor = readWord(device / "vendor");
            try {
                gpu.vendor = static_cast<std::uint32_t>(std::stoul(vendor, nullptr, 16));
            } catch (const std::exception&) {
                continue;
            }
            // a "3D controller" (many laptop GPUs) has no boot_vga at all: it isn't the boot GPU
            gpu.bootVga = readWord(device / "boot_vga") == "1";
            if (const auto driver = std::filesystem::canonical(device / "driver", missing); !missing) {
                gpu.driver = driver.filename().string();
            }
            found.emplace_back(*number, std::move(gpu));
        }
        std::ranges::sort(found, {}, &std::pair<int, GpuDevice>::first);
        std::vector<GpuDevice> gpus;
        for (auto& [number, gpu] : found) gpus.push_back(std::move(gpu));
        return gpus;
    }

    std::optional<GpuOffload> fasterGpu(const std::vector<GpuDevice>& gpus) {
        // without a boot GPU there is no default to move away from
        if (std::ranges::none_of(gpus, &GpuDevice::bootVga)) return std::nullopt;
        const GpuDevice* best = nullptr;
        for (const auto& gpu : gpus) {
            if (gpu.bootVga || (gpu.driver != "nvidia" && !mesaDriver(gpu.driver))) continue;
            if (!best || vendorRank(gpu.vendor) < vendorRank(best->vendor)) best = &gpu;
        }
        if (!best) return std::nullopt;
        GpuOffload offload{.device = *best};
        if (best->driver == "nvidia") {
            offload.environment = {{"__NV_PRIME_RENDER_OFFLOAD", "1"}, {"__GLX_VENDOR_LIBRARY_NAME", "nvidia"}};
        } else {
            // DRI_PRIME=pci-0000_01_00_0 names exactly this card, even beside two others
            std::string address = best->pciAddress;
            std::ranges::replace(address, ':', '_');
            std::ranges::replace(address, '.', '_');
            offload.environment = {{"DRI_PRIME", "pci-" + address}};
        }
        return offload;
    }

    std::string preferGpu(const bool fastest) {
#if defined(__linux__)
        if (!fastest) return "asked to leave it to the system: drawing on the GPU the system picks";
        for (const char* variable : GpuVariables) {
            if (const char* value = std::getenv(variable)) {
                return std::format("{}={} is set: drawing on the GPU it picks", variable, value);
            }
        }
        const auto offload = fasterGpu(listGpus());
        if (!offload) return "no second GPU to draw on: drawing on the GPU the system picks";
        std::string set;
        for (const auto& [variable, value] : offload->environment) {
            ::setenv(variable.c_str(), value.c_str(), 1);
            set += std::format(" {}={}", variable, value);
        }
        const auto& gpu = offload->device;
        return std::format("drawing on the faster GPU, {} {} ({}, driver {}):{}", gpu.vendorName(), gpu.card,
                           gpu.pciAddress, gpu.driver, set);
#else
        (void)fastest;
        return "the GPU is picked by the graphics driver";
#endif
    }
}
