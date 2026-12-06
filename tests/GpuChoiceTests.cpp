// Picking the GPU OpenGL draws on (engine/Graphics/GpuChoice.h): reading the kernel's
// list of GPUs, and which one to send OpenGL to.

#include "TestFramework.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

#include "engine/Graphics/GpuChoice.h"

using namespace ms;
using engine::graphics::GpuDevice;

namespace {
    // A small /sys: drm/cardN/device links to a PCI device folder holding vendor,
    // boot_vga and a driver link, as the kernel lays it out.
    class FakeSysfs {
        std::filesystem::path root;

        static void write(const std::filesystem::path& file, const std::string& text) {
            std::ofstream(file) << text << '\n';
        }

    public:
        FakeSysfs() : root(std::filesystem::temp_directory_path() / "meteorship-gpu-test") {
            std::filesystem::remove_all(root);
            std::filesystem::create_directories(root / "drm");
            std::filesystem::create_directories(root / "drivers");
        }
        ~FakeSysfs() {
            std::error_code ignored;
            std::filesystem::remove_all(root, ignored);
        }
        FakeSysfs(const FakeSysfs&) = delete;
        FakeSysfs& operator=(const FakeSysfs&) = delete;

        [[nodiscard]] std::filesystem::path drm() const { return root / "drm"; }

        // bootVga empty: no boot_vga file (a "3D controller"); driver empty: none bound
        void addCard(const std::string& card, const std::string& address, const std::string& vendor,
                     const std::string& bootVga, const std::string& driver) const {
            const auto device = root / "devices" / address;
            std::filesystem::create_directories(device);
            write(device / "vendor", vendor);
            if (!bootVga.empty()) write(device / "boot_vga", bootVga);
            if (!driver.empty()) {
                std::filesystem::create_directories(root / "drivers" / driver);
                std::filesystem::create_directory_symlink(root / "drivers" / driver, device / "driver");
            }
            std::filesystem::create_directories(root / "drm" / card);
            std::filesystem::create_directory_symlink(device, root / "drm" / card / "device");
        }

        void addFolder(const std::string& name) const { std::filesystem::create_directories(root / "drm" / name); }
    };

    GpuDevice gpu(const std::string& card, const std::uint32_t vendor, const std::string& driver, const bool bootVga,
                  const std::string& address = "0000:01:00.0") {
        return {.card = card, .pciAddress = address, .vendor = vendor, .driver = driver, .bootVga = bootVga};
    }
}

TEST(the_kernels_gpus_are_read_in_card_order) {
    const FakeSysfs sysfs;
    sysfs.addCard("card1", "0000:00:02.0", "0x8086", "1", "i915");
    sysfs.addCard("card0", "0000:01:00.0", "0x10de", "", "nvidia"); // a 3D controller: no boot_vga
    sysfs.addCard("card10", "0000:05:00.0", "0x1002", "0", "");     // nothing bound to it
    sysfs.addFolder("card1-eDP-1"); // a connector
    sysfs.addFolder("renderD128");  // a render node
    const auto gpus = engine::graphics::listGpus(sysfs.drm());
    CHECK(gpus.size() == 3);
    if (gpus.size() != 3) return;
    CHECK(gpus[0].card == "card0" && gpus[1].card == "card1" && gpus[2].card == "card10");
    CHECK(gpus[0].vendor == 0x10de && gpus[0].driver == "nvidia" && !gpus[0].bootVga);
    CHECK(gpus[0].pciAddress == "0000:01:00.0" && gpus[0].vendorName() == "NVIDIA");
    CHECK(gpus[1].vendor == 0x8086 && gpus[1].driver == "i915" && gpus[1].bootVga);
    CHECK(gpus[2].driver.empty() && gpus[2].vendorName() == "AMD");
    CHECK(engine::graphics::listGpus(sysfs.drm() / "missing").empty());
}

TEST(opengl_goes_to_the_gpu_beside_the_boot_one) {
    // a laptop: Intel starts the system, NVIDIA's driver runs the other
    const auto nvidia = engine::graphics::fasterGpu({gpu("card1", 0x8086, "i915", true), gpu("card0", 0x10de, "nvidia", false)});
    CHECK(nvidia && nvidia->device.card == "card0");
    if (nvidia) {
        CHECK(nvidia->environment.size() == 2);
        CHECK(nvidia->environment[0].first == "__NV_PRIME_RENDER_OFFLOAD" && nvidia->environment[0].second == "1");
        CHECK(nvidia->environment[1].first == "__GLX_VENDOR_LIBRARY_NAME" && nvidia->environment[1].second == "nvidia");
    }
    // through Mesa, by its PCI address
    const auto amd = engine::graphics::fasterGpu(
        {gpu("card0", 0x8086, "i915", true), gpu("card1", 0x1002, "amdgpu", false, "0000:03:00.0")});
    CHECK(amd && amd->environment.size() == 1 && amd->environment[0].first == "DRI_PRIME" &&
          amd->environment[0].second == "pci-0000_03_00_0");
    // NVIDIA or AMD before another Intel
    const auto ranked = engine::graphics::fasterGpu({gpu("card0", 0x8086, "i915", true), gpu("card1", 0x8086, "xe", false),
                                                     gpu("card2", 0x1002, "amdgpu", false)});
    CHECK(ranked && ranked->device.card == "card2");
}

TEST(with_nothing_better_opengl_stays_where_it_is) {
    // one GPU
    CHECK(!engine::graphics::fasterGpu({gpu("card0", 0x10de, "nvidia", true)}));
    // no boot GPU: no telling which is the default
    CHECK(!engine::graphics::fasterGpu({gpu("card0", 0x8086, "i915", false), gpu("card1", 0x10de, "nvidia", false)}));
    // the other one has no driver, or one nothing here can reach
    CHECK(!engine::graphics::fasterGpu({gpu("card0", 0x8086, "i915", true), gpu("card1", 0x10de, "", false)}));
    CHECK(!engine::graphics::fasterGpu({gpu("card0", 0x8086, "i915", true), gpu("card1", 0x10de, "vfio-pci", false)}));
    CHECK(!engine::graphics::fasterGpu({}));
}
