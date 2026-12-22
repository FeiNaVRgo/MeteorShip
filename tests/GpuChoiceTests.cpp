// Picking the GPU OpenGL draws on (engine/Graphics/GpuChoice.h): reading and naming the
// kernel's GPUs, putting them in order, fastest first, and what sends OpenGL to one.

#include "TestFramework.h"

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include "engine/Graphics/GpuChoice.h"

using namespace ms;
using engine::graphics::GpuDevice;

namespace {
    // Not on Windows, where these folders can't be made (it takes no ':' in a name, and MinGW's
    // library makes no symlinks). The game only reads them on Linux (chooseGpu).
#if !defined(_WIN32)
    // A small /sys: drm/cardN/device links to a PCI device folder holding vendor, device,
    // boot_vga and a driver link, as the kernel lays it out. Beside it, the name sources:
    // NVIDIA's driver folder and a pci.ids file.
    class FakeSysfs {
        std::filesystem::path root;

    public:
        static void write(const std::filesystem::path& file, const std::string& text) {
            std::filesystem::create_directories(file.parent_path());
            std::ofstream(file) << text << '\n';
        }

        FakeSysfs() : root(std::filesystem::temp_directory_path() / "meteorship-gpu-test") {
            std::filesystem::remove_all(root);
            std::filesystem::create_directories(root / "drm");
            write(root / "pci.ids",
                  "# vendor\n"
                  "1002  Advanced Micro Devices, Inc. [AMD/ATI]\n"
                  "\t73ff  Navi 23 [Radeon RX 6600/6600 XT/6600M]\n"
                  "8086  Intel Corporation\n"
                  "\t9bc4  CometLake-H GT2 [UHD Graphics]\n"
                  "\t\t1043 1e21  a subsystem line\n"
                  "\t9bc5  Some Graphics Without Brackets\n"
                  "C 03  Display controller\n");
        }
        ~FakeSysfs() {
            std::error_code ignored;
            std::filesystem::remove_all(root, ignored);
        }
        FakeSysfs(const FakeSysfs&) = delete;
        FakeSysfs& operator=(const FakeSysfs&) = delete;

        [[nodiscard]] std::filesystem::path drm() const { return root / "drm"; }
        [[nodiscard]] engine::graphics::GpuNameSources names() const {
            return {.nvidia = root / "nvidia", .pciIds = {root / "pci.ids"}};
        }

        // bootVga empty: no boot_vga file (a "3D controller"); driver empty: none bound
        void addCard(const std::string& card, const std::string& address, const std::string& vendor,
                     const std::string& device, const std::string& bootVga, const std::string& driver) const {
            const auto folder = root / "devices" / address;
            write(folder / "vendor", vendor);
            write(folder / "device", device);
            if (!bootVga.empty()) write(folder / "boot_vga", bootVga);
            if (!driver.empty()) {
                std::filesystem::create_directories(root / "drivers" / driver);
                std::filesystem::create_directory_symlink(root / "drivers" / driver, folder / "driver");
            }
            std::filesystem::create_directories(root / "drm" / card);
            std::filesystem::create_directory_symlink(folder, root / "drm" / card / "device");
        }

        void addFile(const std::string& relative, const std::string& text) const { write(root / relative, text); }
        void addFolder(const std::string& name) const { std::filesystem::create_directories(root / "drm" / name); }
    };
#endif

    GpuDevice gpu(const std::string& card, const std::uint32_t vendor, const std::string& driver, const bool bootVga,
                  const std::string& address = "0000:01:00.0", const std::uint64_t vram = 0) {
        GpuDevice made{.card = card, .pciAddress = address, .vendor = vendor, .driver = driver, .bootVga = bootVga};
        made.vram = vram;
        made.name = made.vendorName() + " " + card;
        return made;
    }

    constexpr std::uint64_t GiB = std::uint64_t{1} << 30;
}

#if !defined(_WIN32) // FakeSysfs
TEST(the_kernels_gpus_are_read_named_and_in_card_order) {
    const FakeSysfs sysfs;
    sysfs.addCard("card1", "0000:00:02.0", "0x8086", "0x9bc4", "1", "i915");
    sysfs.addCard("card0", "0000:01:00.0", "0x10de", "0x2520", "", "nvidia"); // a 3D controller: no boot_vga
    sysfs.addCard("card10", "0000:05:00.0", "0x1002", "0x73ff", "0", "amdgpu");
    sysfs.addCard("card11", "0000:06:00.0", "0x8086", "0x9bc5", "0", "");   // nothing bound to it
    sysfs.addCard("card12", "0000:07:00.0", "0x1b36", "0x0100", "0", "");   // a vendor nobody lists
    sysfs.addFile("nvidia/0000:01:00.0/information", "Model: \t\t NVIDIA GeForce RTX 3060 Laptop GPU\nIRQ:   162");
    sysfs.addFile("devices/0000:05:00.0/mem_info_vram_total", "8573157376");
    sysfs.addFolder("card1-eDP-1"); // a connector
    sysfs.addFolder("renderD128");  // a render node
    const auto gpus = engine::graphics::listGpus(sysfs.drm(), sysfs.names());
    CHECK(gpus.size() == 5);
    if (gpus.size() != 5) return;
    CHECK(gpus[0].card == "card0" && gpus[1].card == "card1" && gpus[2].card == "card10");
    CHECK(gpus[0].vendor == 0x10de && gpus[0].driver == "nvidia" && !gpus[0].bootVga);
    CHECK(gpus[0].pciAddress == "0000:01:00.0" && gpus[0].device == 0x2520);
    // NVIDIA's driver says the name; the others come from pci.ids, the part in brackets
    CHECK(gpus[0].name == "NVIDIA GeForce RTX 3060 Laptop GPU");
    CHECK(gpus[1].name == "Intel UHD Graphics" && gpus[1].bootVga);
    CHECK(gpus[2].name == "AMD Radeon RX 6600/6600 XT/6600M" && gpus[2].vram == 8573157376);
    CHECK(gpus[3].name == "Intel Some Graphics Without Brackets" && gpus[3].driver.empty());
    CHECK(gpus[4].name == "0x1b36 GPU 0000:07:00.0");
    CHECK(engine::graphics::listGpus(sysfs.drm() / "missing").empty());
}

TEST(two_gpus_of_a_kind_are_told_apart) {
    const FakeSysfs sysfs;
    sysfs.addCard("card0", "0000:03:00.0", "0x1002", "0x73ff", "1", "amdgpu");
    sysfs.addCard("card1", "0000:04:00.0", "0x1002", "0x73ff", "0", "amdgpu");
    const auto gpus = engine::graphics::listGpus(sysfs.drm(), sysfs.names());
    CHECK(gpus.size() == 2 && gpus[0].name == "AMD Radeon RX 6600/6600 XT/6600M (card0)" &&
          gpus[1].name == "AMD Radeon RX 6600/6600 XT/6600M (card1)");
}
#endif

TEST(gpus_are_put_fastest_first) {
    // a laptop: Intel starts the system, NVIDIA's card is the fast one
    const auto laptop = engine::graphics::drawableGpus({gpu("card1", 0x8086, "i915", true), gpu("card0", 0x10de, "nvidia", false)});
    CHECK(laptop.size() == 2 && laptop[0].card == "card0" && laptop[1].card == "card1");
    // a desktop whose NVIDIA card starts the system, the processor's Intel GPU on too: stay
    const auto desktop = engine::graphics::drawableGpus({gpu("card0", 0x10de, "nvidia", true), gpu("card1", 0x8086, "i915", false)});
    CHECK(desktop.size() == 2 && desktop[0].card == "card0" && desktop[0].bootVga);
    // AMD in the processor (little memory of its own) and an AMD card
    const auto amd = engine::graphics::drawableGpus(
        {gpu("card0", 0x1002, "amdgpu", true, "0000:05:00.0", GiB / 2), gpu("card1", 0x1002, "amdgpu", false, "0000:03:00.0", 8 * GiB)});
    CHECK(amd.size() == 2 && amd[0].card == "card1");
    // as fast as each other: the one the system started on
    const auto even = engine::graphics::drawableGpus({gpu("card0", 0x10de, "nvidia", false), gpu("card1", 0x10de, "nvidia", true)});
    CHECK(even.size() == 2 && even[0].card == "card1");
    // one OpenGL can't be sent to (no driver, or one nothing here reaches) isn't listed
    const auto reachable = engine::graphics::drawableGpus(
        {gpu("card0", 0x8086, "i915", true), gpu("card1", 0x10de, "", false), gpu("card2", 0x10de, "vfio-pci", false)});
    CHECK(reachable.size() == 1 && reachable[0].card == "card0");
    // one GPU: just that one
    CHECK(engine::graphics::drawableGpus({gpu("card0", 0x10de, "nvidia", true)}).size() == 1);
    // no boot GPU: no telling where OpenGL goes, so nothing to choose from
    CHECK(engine::graphics::drawableGpus({gpu("card0", 0x8086, "i915", false), gpu("card1", 0x10de, "nvidia", false)}).empty());
    CHECK(engine::graphics::drawableGpus({}).empty());
}

TEST(each_gpu_is_reached_its_own_way) {
    // the boot GPU needs nothing
    CHECK(engine::graphics::offloadEnvironment(gpu("card0", 0x8086, "i915", true)).empty());
    const auto nvidia = engine::graphics::offloadEnvironment(gpu("card1", 0x10de, "nvidia", false));
    CHECK(nvidia.size() == 2 && nvidia[0].first == "__NV_PRIME_RENDER_OFFLOAD" && nvidia[0].second == "1" &&
          nvidia[1].first == "__GLX_VENDOR_LIBRARY_NAME" && nvidia[1].second == "nvidia");
    // through Mesa, by its PCI address
    const auto amd = engine::graphics::offloadEnvironment(gpu("card1", 0x1002, "amdgpu", false, "0000:03:00.0"));
    CHECK(amd.size() == 2 && amd[0].first == "DRI_PRIME" && amd[0].second == "pci-0000_03_00_0" &&
          amd[1].first == "__GLX_VENDOR_LIBRARY_NAME" && amd[1].second == "mesa");
}

TEST(the_setting_names_a_gpu_or_takes_the_fastest) {
    const auto gpus = engine::graphics::drawableGpus(
        {gpu("card1", 0x8086, "i915", true, "0000:00:02.0"), gpu("card0", 0x10de, "nvidia", false, "0000:01:00.0")});
    const auto* fastest = engine::graphics::resolveGpu(gpus, "fastest");
    CHECK(fastest && fastest->card == "card0");
    const auto* named = engine::graphics::resolveGpu(gpus, "0000:00:02.0");
    CHECK(named && named->card == "card1");
    // a GPU this machine doesn't have (settings from another one): the fastest
    const auto* gone = engine::graphics::resolveGpu(gpus, "0000:09:00.0");
    CHECK(gone && gone->card == "card0");
    // what an earlier version saved for "the one the system starts on"
    const auto* system = engine::graphics::resolveGpu(gpus, "system");
    CHECK(system && system->bootVga);
    CHECK(engine::graphics::resolveGpu({}, "fastest") == nullptr);
}
