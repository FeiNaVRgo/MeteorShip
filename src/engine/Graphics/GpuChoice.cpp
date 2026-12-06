#include "engine/Graphics/GpuChoice.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <format>
#include <fstream>
#include <optional>
#include <set>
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

        // a hex number ("0x10de", "9bc4"), or nullopt
        std::optional<std::uint64_t> hex(const std::string& text) {
            try {
                std::size_t used = 0;
                const auto value = std::stoull(text, &used, 16);
                if (used != text.size()) return std::nullopt;
                return value;
            } catch (const std::exception&) {
                return std::nullopt;
            }
        }

        std::string trimmed(const std::string& text) {
            const auto first = text.find_first_not_of(" \t\r\n");
            if (first == std::string::npos) return {};
            return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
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

        // NVIDIA's driver names its cards as they are sold
        std::string nvidiaName(const std::filesystem::path& folder, const std::string& address) {
            std::ifstream file(folder / address / "information");
            std::string line;
            while (std::getline(file, line)) {
                if (line.starts_with("Model:")) return trimmed(line.substr(6));
            }
            return {};
        }

        // The device's line in a pci.ids file: vendors at the start of a line ("8086  Intel
        // Corporation"), their devices one tab in ("\t9bc4  CometLake-H GT2 [UHD Graphics]").
        // The part in brackets is the name it is sold under; "" when it isn't listed.
        std::string pciIdsName(const std::filesystem::path& file, const std::uint32_t vendor, const std::uint32_t device) {
            std::ifstream ids(file);
            std::string line;
            bool inVendor = false;
            while (std::getline(ids, line)) {
                if (line.empty() || line[0] == '#') continue;
                if (line[0] != '\t') {
                    // the list is in vendor order: past ours, it isn't there
                    if (inVendor) break;
                    inVendor = line.size() > 4 && hex(line.substr(0, 4)) == vendor;
                    continue;
                }
                if (!inVendor || line.size() < 8 || line[1] == '\t') continue;
                if (hex(line.substr(1, 4)) != device) continue;
                const std::string name = trimmed(line.substr(5));
                const auto open = name.find('[');
                const auto close = name.rfind(']');
                return open != std::string::npos && close != std::string::npos && close > open
                    ? name.substr(open + 1, close - open - 1)
                    : name;
            }
            return {};
        }

        std::string nameOf(const GpuDevice& gpu, const GpuNameSources& sources) {
            if (gpu.driver == "nvidia") {
                if (auto name = nvidiaName(sources.nvidia, gpu.pciAddress); !name.empty()) return name;
            }
            for (const auto& file : sources.pciIds) {
                if (!std::filesystem::exists(file)) continue;
                const std::string name = pciIdsName(file, gpu.vendor, gpu.device);
                if (name.empty()) break;
                // "UHD Graphics" -> "Intel UHD Graphics"; "NVIDIA ..." stays as it is
                return name.starts_with(gpu.vendorName()) ? name : gpu.vendorName() + " " + name;
            }
            return gpu.vendorName() + " GPU " + gpu.pciAddress;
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

    std::vector<GpuDevice> listGpus(const std::filesystem::path& drm, const GpuNameSources& names) {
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
            const auto vendor = hex(readWord(device / "vendor"));
            if (!vendor) continue;
            GpuDevice gpu{.card = name, .pciAddress = real.filename().string(), .vendor = static_cast<std::uint32_t>(*vendor)};
            gpu.device = static_cast<std::uint32_t>(hex(readWord(device / "device")).value_or(0));
            // a "3D controller" (many laptop GPUs) has no boot_vga at all: it isn't the boot GPU
            gpu.bootVga = readWord(device / "boot_vga") == "1";
            gpu.vram = std::stoull("0" + readWord(device / "mem_info_vram_total"));
            if (const auto driver = std::filesystem::canonical(device / "driver", missing); !missing) {
                gpu.driver = driver.filename().string();
            }
            gpu.name = nameOf(gpu, names);
            found.emplace_back(*number, std::move(gpu));
        }
        std::ranges::sort(found, {}, &std::pair<int, GpuDevice>::first);
        std::vector<GpuDevice> gpus;
        for (auto& [number, gpu] : found) gpus.push_back(std::move(gpu));
        // two of the same kind: tell them apart by their card
        std::set<std::string> seen;
        std::set<std::string> twice;
        for (const auto& gpu : gpus) {
            if (!seen.insert(gpu.name).second) twice.insert(gpu.name);
        }
        for (auto& gpu : gpus) {
            if (twice.contains(gpu.name)) gpu.name += " (" + gpu.card + ")";
        }
        return gpus;
    }

    int speedRank(const GpuDevice& gpu) {
        switch (gpu.vendor) {
            case Nvidia: return 3;
            case Amd:
                // an AMD GPU in the processor shares the system's memory and has little of its own
                if (gpu.vram == 0) return 2;
                return gpu.vram >= (std::uint64_t{2} << 30) ? 3 : 1;
            case Intel: return gpu.name.find("Arc") != std::string::npos ? 2 : 1;
            default: return 1;
        }
    }

    std::vector<GpuDevice> drawableGpus(const std::vector<GpuDevice>& gpus) {
        if (std::ranges::none_of(gpus, &GpuDevice::bootVga)) return {};
        std::vector<GpuDevice> drawable;
        for (const auto& gpu : gpus) {
            if (gpu.bootVga || gpu.driver == "nvidia" || mesaDriver(gpu.driver)) drawable.push_back(gpu);
        }
        std::ranges::stable_sort(drawable, [](const GpuDevice& a, const GpuDevice& b) {
            if (speedRank(a) != speedRank(b)) return speedRank(a) > speedRank(b);
            return a.bootVga && !b.bootVga;
        });
        return drawable;
    }

    std::vector<std::pair<std::string, std::string>> offloadEnvironment(const GpuDevice& gpu) {
        if (gpu.bootVga) return {};
        if (gpu.driver == "nvidia") return {{"__NV_PRIME_RENDER_OFFLOAD", "1"}, {"__GLX_VENDOR_LIBRARY_NAME", "nvidia"}};
        // DRI_PRIME=pci-0000_01_00_0 names exactly this card, even beside two others; Mesa
        // must be the one answering for it, also where NVIDIA's driver runs the screen
        std::string address = gpu.pciAddress;
        std::ranges::replace(address, ':', '_');
        std::ranges::replace(address, '.', '_');
        return {{"DRI_PRIME", "pci-" + address}, {"__GLX_VENDOR_LIBRARY_NAME", "mesa"}};
    }

    const GpuDevice* resolveGpu(const std::vector<GpuDevice>& drawable, const std::string& setting) {
        if (drawable.empty()) return nullptr;
        auto named = std::ranges::find(drawable, setting, &GpuDevice::pciAddress);
        // "system", as an earlier version of the settings said: the one the system started on
        if (setting == "system") named = std::ranges::find_if(drawable, &GpuDevice::bootVga);
        return named != drawable.end() ? &*named : &drawable.front();
    }

    GpuSetup chooseGpu(const std::string& setting) {
        GpuSetup setup;
#if defined(__linux__)
        setup.gpus = drawableGpus(listGpus());
        for (const char* variable : GpuVariables) {
            if (const char* value = std::getenv(variable)) {
                setup.summary = std::format("{}={} is set: drawing on the GPU it picks", variable, value);
                return setup;
            }
        }
        const auto* gpu = resolveGpu(setup.gpus, setting);
        if (!gpu) {
            setup.summary = "the kernel lists no GPU to choose from: drawing on the one the system picks";
            return setup;
        }
        setup.chosen = gpu->pciAddress;
        std::string set;
        for (const auto& [variable, value] : offloadEnvironment(*gpu)) {
            ::setenv(variable.c_str(), value.c_str(), 1);
            set += std::format(" {}={}", variable, value);
        }
        const bool named = gpu->pciAddress == setting || (setting == "system" && gpu->bootVga);
        const bool missing = !named && !setting.empty() && setting != "fastest";
        setup.summary = std::format("drawing on {} ({}, {}, driver {}), {}{}{}", gpu->name, gpu->card, gpu->pciAddress,
                                    gpu->driver, named ? "as the settings ask" : "the fastest",
                                    missing ? std::format(" (the settings' GPU {} isn't here)", setting) : "",
                                    set.empty() ? "" : std::format(";{}", set));
#else
        (void)setting;
        setup.summary = "the GPU is picked by the graphics driver";
#endif
        return setup;
    }
}
