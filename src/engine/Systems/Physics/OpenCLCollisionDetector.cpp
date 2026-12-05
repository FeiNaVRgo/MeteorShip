#include "engine/Systems/Physics/OpenCLCollisionDetector.h"

#include <string>
#include <string_view>
#include <vector>

#include "engine/Utility/Log.h"

static_assert(sizeof(ms::engine::systems::SatTrianglePair) == 12 * sizeof(float),
              "the OpenCL kernel reads each triangle pair as 12 floats");

#if defined(METEORSHIP_HAS_OPENCL)

#define CL_TARGET_OPENCL_VERSION 120
#include <CL/cl.h>

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <utility>

#include "engine/Utility/DataPath.h"

namespace ms::engine::systems {
    namespace {
        void checkOpenCLError(const cl_int error, const char* operation) {
            if (error != CL_SUCCESS) {
                throw std::runtime_error(
                    std::string(operation) + " failed with OpenCL error " + std::to_string(error));
            }
        }

        std::string loadKernelSource() {
            const auto kernelPath = utility::dataPath("assets/shaders/detect_collision.cl");
            std::ifstream file(kernelPath, std::ios::binary);
            if (!file) {
                throw std::runtime_error("Unable to open OpenCL SAT kernel: " + kernelPath.string());
            }
            std::string source(std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{});
            if (source.empty()) {
                throw std::runtime_error("OpenCL SAT kernel is empty");
            }
            return source;
        }

        struct DeviceEntry {
            cl_platform_id platform;
            cl_device_id device;
            std::string name;
        };

        std::string getDeviceName(const cl_device_id device) {
            size_t nameSize = 0;
            if (clGetDeviceInfo(device, CL_DEVICE_NAME, 0, nullptr, &nameSize) != CL_SUCCESS || nameSize == 0) {
                return "Unknown OpenCL device";
            }
            std::string name(nameSize, '\0');
            if (clGetDeviceInfo(device, CL_DEVICE_NAME, nameSize, name.data(), nullptr) != CL_SUCCESS) {
                return "Unknown OpenCL device";
            }
            while (!name.empty() && (name.back() == '\0' || name.back() == ' ')) {
                name.pop_back();
            }
            return name;
        }

        std::vector<DeviceEntry> enumerateDevices(const bool gpuOnly) {
            std::vector<DeviceEntry> devices;
            cl_uint platformCount = 0;
            // no OpenCL driver installed at all also ends up here
            if (clGetPlatformIDs(0, nullptr, &platformCount) != CL_SUCCESS || platformCount == 0) {
                return devices;
            }
            std::vector<cl_platform_id> platforms(platformCount);
            if (clGetPlatformIDs(platformCount, platforms.data(), nullptr) != CL_SUCCESS) {
                return devices;
            }

            const cl_device_type type = gpuOnly ? CL_DEVICE_TYPE_GPU : CL_DEVICE_TYPE_ALL;
            for (const auto platform : platforms) {
                cl_uint deviceCount = 0;
                if (clGetDeviceIDs(platform, type, 0, nullptr, &deviceCount) != CL_SUCCESS || deviceCount == 0) {
                    continue;
                }
                std::vector<cl_device_id> platformDevices(deviceCount);
                if (clGetDeviceIDs(platform, type, deviceCount, platformDevices.data(), nullptr) != CL_SUCCESS) {
                    continue;
                }
                for (const auto device : platformDevices) {
                    devices.push_back({platform, device, getDeviceName(device)});
                }
            }
            return devices;
        }
    }

    class OpenCLCollisionDetector::Impl {
        std::vector<DeviceEntry> devices;
        std::vector<std::string> deviceNames;
        int active = -1;

        cl_context context{};
        cl_command_queue queue{};
        cl_program program{};
        cl_kernel satKernel{};
        // kept between calls and only grown, so a step doesn't allocate on the device
        cl_mem vertexBuffer{};
        cl_mem contactBuffer{};
        std::size_t bufferCapacity = 0;
        std::vector<std::array<float, 4>> results;

        void releaseBuffers() {
            if (contactBuffer) clReleaseMemObject(std::exchange(contactBuffer, nullptr));
            if (vertexBuffer) clReleaseMemObject(std::exchange(vertexBuffer, nullptr));
            bufferCapacity = 0;
        }

        void ensureCapacity(const std::size_t pairCount) {
            if (pairCount <= bufferCapacity) return;
            releaseBuffers();
            std::size_t capacity = 256;
            while (capacity < pairCount) capacity *= 2;
            cl_int error = CL_SUCCESS;
            vertexBuffer = clCreateBuffer(context, CL_MEM_READ_ONLY,
                                          capacity * sizeof(SatTrianglePair), nullptr, &error);
            checkOpenCLError(error, "clCreateBuffer(vertices)");
            contactBuffer = clCreateBuffer(context, CL_MEM_WRITE_ONLY,
                                           capacity * sizeof(std::array<float, 4>), nullptr, &error);
            checkOpenCLError(error, "clCreateBuffer(contacts)");
            bufferCapacity = capacity;
        }

    public:
        explicit Impl(const bool gpuOnly)
            : devices(enumerateDevices(gpuOnly)) {
            for (const auto& device : devices) deviceNames.push_back(device.name);
        }

        ~Impl() { release(); }

        void release() {
            releaseBuffers();
            if (satKernel) clReleaseKernel(std::exchange(satKernel, nullptr));
            if (program) clReleaseProgram(std::exchange(program, nullptr));
            if (queue) clReleaseCommandQueue(std::exchange(queue, nullptr));
            if (context) clReleaseContext(std::exchange(context, nullptr));
            active = -1;
        }

        [[nodiscard]] const std::vector<std::string>& names() const { return deviceNames; }
        [[nodiscard]] int activeIndex() const { return active; }

        bool select(const std::size_t index) {
            release();
            if (index >= devices.size()) {
                logging::warn("OpenCL device {} doesn't exist; collision runs on the CPU", index);
                return false;
            }
            const auto& [platform, device, name] = devices[index];
            try {
                cl_int error = CL_SUCCESS;
                const cl_context_properties properties[] = {
                    CL_CONTEXT_PLATFORM, reinterpret_cast<cl_context_properties>(platform), 0
                };
                context = clCreateContext(properties, 1, &device, nullptr, nullptr, &error);
                checkOpenCLError(error, "clCreateContext");
                queue = clCreateCommandQueue(context, device, 0, &error);
                checkOpenCLError(error, "clCreateCommandQueue");

                const auto source = loadKernelSource();
                const auto* sourceData = source.c_str();
                const auto sourceLength = source.size();
                program = clCreateProgramWithSource(context, 1, &sourceData, &sourceLength, &error);
                checkOpenCLError(error, "clCreateProgramWithSource");
                error = clBuildProgram(program, 1, &device, nullptr, nullptr, nullptr);
                if (error != CL_SUCCESS) {
                    size_t logSize = 0;
                    clGetProgramBuildInfo(program, device, CL_PROGRAM_BUILD_LOG, 0, nullptr, &logSize);
                    std::string buildLog(logSize, '\0');
                    if (logSize > 0) {
                        clGetProgramBuildInfo(program, device, CL_PROGRAM_BUILD_LOG, logSize,
                                              buildLog.data(), nullptr);
                    }
                    throw std::runtime_error("OpenCL SAT kernel build failed: " + buildLog);
                }
                satKernel = clCreateKernel(program, "detect_sat_triangle_pairs", &error);
                checkOpenCLError(error, "clCreateKernel(SAT)");
                active = static_cast<int>(index);
                logging::info("Collision detection uses OpenCL device {}", name);
                return true;
            } catch (const std::exception& error) {
                release();
                logging::warn("Can't use OpenCL device {} for collision, using the CPU: {}", name, error.what());
                return false;
            }
        }

        // throws on any OpenCL error; the caller falls back to the CPU
        void detect(const std::span<const SatTrianglePair> pairs, std::vector<SatContact>& contacts) {
            if (pairs.size() > std::numeric_limits<cl_uint>::max()) {
                throw std::runtime_error("too many triangle pairs for the OpenCL SAT kernel");
            }
            ensureCapacity(pairs.size());
            const auto pairCount = static_cast<cl_uint>(pairs.size());
            checkOpenCLError(clEnqueueWriteBuffer(queue, vertexBuffer, CL_FALSE, 0,
                                                  pairs.size_bytes(), pairs.data(), 0, nullptr, nullptr),
                             "clEnqueueWriteBuffer");
            checkOpenCLError(clSetKernelArg(satKernel, 0, sizeof(cl_mem), &vertexBuffer), "clSetKernelArg(vertices)");
            checkOpenCLError(clSetKernelArg(satKernel, 1, sizeof(cl_mem), &contactBuffer), "clSetKernelArg(contacts)");
            checkOpenCLError(clSetKernelArg(satKernel, 2, sizeof(pairCount), &pairCount), "clSetKernelArg(pair count)");
            const size_t globalSize = pairs.size();
            checkOpenCLError(clEnqueueNDRangeKernel(queue, satKernel, 1, nullptr, &globalSize, nullptr,
                                                    0, nullptr, nullptr),
                             "clEnqueueNDRangeKernel");
            results.resize(pairs.size());
            // blocking read: the queue is in order, so the write and kernel are done too
            checkOpenCLError(clEnqueueReadBuffer(queue, contactBuffer, CL_TRUE, 0,
                                                 results.size() * sizeof(results.front()), results.data(),
                                                 0, nullptr, nullptr),
                             "clEnqueueReadBuffer");

            contacts.resize(pairs.size());
            for (std::size_t i = 0; i < results.size(); ++i) {
                const auto& result = results[i];
                contacts[i] = {
                    .intersects = result[3] != 0.f,
                    .normal = {result[0], result[1]},
                    .penetration = result[2]
                };
            }
        }

        [[nodiscard]] bool ready() const { return satKernel != nullptr; }
    };

    bool OpenCLCollisionDetector::builtWithOpenCL() { return true; }

    bool OpenCLCollisionDetector::detect(const std::span<const SatTrianglePair> trianglePairs,
                                         std::vector<SatContact>& contacts) {
        if (!impl->ready()) return false;
        if (trianglePairs.empty()) {
            contacts.clear();
            return true;
        }
        try {
            impl->detect(trianglePairs, contacts);
            return true;
        } catch (const std::exception& error) {
            impl->release();
            logging::warn("OpenCL collision detection failed, switching to the CPU: {}", error.what());
            return false;
        }
    }
}

#else // built without OpenCL: the CPU path only

namespace ms::engine::systems {
    class OpenCLCollisionDetector::Impl {
        std::vector<std::string> deviceNames;

    public:
        explicit Impl(bool) {}
        void release() {}
        [[nodiscard]] const std::vector<std::string>& names() const { return deviceNames; }
        [[nodiscard]] int activeIndex() const { return -1; }
        bool select(std::size_t) {
            logging::warn("This build has no OpenCL support; collision runs on the CPU");
            return false;
        }
    };

    bool OpenCLCollisionDetector::builtWithOpenCL() { return false; }

    bool OpenCLCollisionDetector::detect(std::span<const SatTrianglePair>, std::vector<SatContact>&) {
        return false;
    }
}

#endif

namespace ms::engine::systems {
    OpenCLCollisionDetector::OpenCLCollisionDetector(const bool gpuOnly)
        : impl(std::make_unique<Impl>(gpuOnly)) {}

    OpenCLCollisionDetector::~OpenCLCollisionDetector() = default;

    const std::vector<std::string>& OpenCLCollisionDetector::getAvailableDeviceNames() const {
        return impl->names();
    }

    bool OpenCLCollisionDetector::selectDevice(const std::size_t index) {
        return impl->select(index);
    }

    void OpenCLCollisionDetector::useCpu() {
        if (impl->activeIndex() >= 0) logging::info("Collision detection uses the CPU");
        impl->release();
    }

    bool OpenCLCollisionDetector::useBackend(const std::string_view backend) {
        const auto& names = impl->names();
        if (backend.empty() || backend == "cpu") {
            useCpu();
            return false;
        }
        if (backend == "auto") {
            if (names.empty()) {
                logging::info("No OpenCL device found; collision runs on the CPU");
                useCpu();
                return false;
            }
            return selectDevice(0);
        }
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (names[i] == backend) return selectDevice(i);
        }
        logging::warn("OpenCL device \"{}\" from the settings wasn't found; collision runs on the CPU", backend);
        useCpu();
        return false;
    }

    bool OpenCLCollisionDetector::isActive() const {
        return impl->activeIndex() >= 0;
    }

    int OpenCLCollisionDetector::activeIndex() const {
        return impl->activeIndex();
    }

    std::string OpenCLCollisionDetector::activeName() const {
        const auto index = impl->activeIndex();
        return index >= 0 ? impl->names()[static_cast<std::size_t>(index)] : std::string("CPU");
    }
}
