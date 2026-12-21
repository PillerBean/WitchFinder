#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS
#endif

#include "core/gpu/java263_opencl.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#pragma warning(push, 0)
#define CL_TARGET_OPENCL_VERSION 120
#include <CL/cl.h>
#pragma warning(pop)

#include "core/gpu/java263_opencl_kernel.hpp"

extern "C" {
#include "noise263.h"
}

namespace witchfinder::java263::gpu {
namespace {

constexpr int kMaxNoiseLayers = 9;
constexpr int kChunk = 4096;

struct OclApi {
    void* dll = nullptr;
    cl_int(CL_API_CALL* GetPlatformIDs)(cl_uint, cl_platform_id*, cl_uint*) = nullptr;
    cl_int(CL_API_CALL* GetDeviceIDs)(cl_platform_id, cl_device_type, cl_uint, cl_device_id*, cl_uint*) = nullptr;
    cl_int(CL_API_CALL* GetDeviceInfo)(cl_device_id, cl_device_info, size_t, void*, size_t*) = nullptr;
    cl_context(CL_API_CALL* CreateContext)(const cl_context_properties*, cl_uint, const cl_device_id*,
                                           void(CL_CALLBACK*)(const char*, const void*, size_t, void*), void*,
                                           cl_int*) = nullptr;
    cl_command_queue(CL_API_CALL* CreateCommandQueue)(cl_context, cl_device_id, cl_command_queue_properties,
                                                       cl_int*) = nullptr;
    cl_program(CL_API_CALL* CreateProgramWithSource)(cl_context, cl_uint, const char**, const size_t*,
                                                     cl_int*) = nullptr;
    cl_program(CL_API_CALL* CreateProgramWithBinary)(cl_context, cl_uint, const cl_device_id*,
                                                     const size_t*, const unsigned char**,
                                                     cl_int*, cl_int*) = nullptr;
    cl_int(CL_API_CALL* BuildProgram)(cl_program, cl_uint, const cl_device_id*, const char*,
                                      void(CL_CALLBACK*)(cl_program, void*), void*) = nullptr;
    cl_int(CL_API_CALL* GetProgramInfo)(cl_program, cl_program_info, size_t, void*, size_t*) = nullptr;
    cl_int(CL_API_CALL* GetProgramBuildInfo)(cl_program, cl_device_id, cl_program_build_info, size_t,
                                             void*, size_t*) = nullptr;
    cl_kernel(CL_API_CALL* CreateKernel)(cl_program, const char*, cl_int*) = nullptr;
    cl_int(CL_API_CALL* SetKernelArg)(cl_kernel, cl_uint, size_t, const void*) = nullptr;
    cl_mem(CL_API_CALL* CreateBuffer)(cl_context, cl_mem_flags, size_t, void*, cl_int*) = nullptr;
    cl_int(CL_API_CALL* EnqueueWriteBuffer)(cl_command_queue, cl_mem, cl_bool, size_t, size_t,
                                            const void*, cl_uint, const cl_event*, cl_event*) = nullptr;
    cl_int(CL_API_CALL* EnqueueReadBuffer)(cl_command_queue, cl_mem, cl_bool, size_t, size_t,
                                           void*, cl_uint, const cl_event*, cl_event*) = nullptr;
    cl_int(CL_API_CALL* EnqueueNDRangeKernel)(cl_command_queue, cl_kernel, cl_uint, const size_t*,
                                              const size_t*, const size_t*, cl_uint, const cl_event*,
                                              cl_event*) = nullptr;
    cl_int(CL_API_CALL* Finish)(cl_command_queue) = nullptr;
    cl_int(CL_API_CALL* ReleaseKernel)(cl_kernel) = nullptr;
    cl_int(CL_API_CALL* ReleaseProgram)(cl_program) = nullptr;
    cl_int(CL_API_CALL* ReleaseMemObject)(cl_mem) = nullptr;
    cl_int(CL_API_CALL* ReleaseCommandQueue)(cl_command_queue) = nullptr;
    cl_int(CL_API_CALL* ReleaseContext)(cl_context) = nullptr;

    bool load(std::string* err) {
#ifdef _WIN32
        dll = static_cast<void*>(LoadLibraryA("OpenCL.dll"));
#else
        dll = nullptr;
#endif
        if (!dll) {
            *err = "OpenCL.dll not found";
            return false;
        }
#ifdef _WIN32
#define WF_OCL_LOAD(name)                                                                    \
    do {                                                                                     \
        name = reinterpret_cast<decltype(name)>(GetProcAddress(static_cast<HMODULE>(dll),    \
                                                               "cl" #name));                 \
        if (!name) {                                                                         \
            *err = std::string("missing OpenCL symbol: cl") + #name;                         \
            return false;                                                                    \
        }                                                                                    \
    } while (0)
        WF_OCL_LOAD(GetPlatformIDs);
        WF_OCL_LOAD(GetDeviceIDs);
        WF_OCL_LOAD(GetDeviceInfo);
        WF_OCL_LOAD(CreateContext);
        WF_OCL_LOAD(CreateCommandQueue);
        WF_OCL_LOAD(CreateProgramWithSource);
        WF_OCL_LOAD(CreateProgramWithBinary);
        WF_OCL_LOAD(BuildProgram);
        WF_OCL_LOAD(GetProgramInfo);
        WF_OCL_LOAD(GetProgramBuildInfo);
        WF_OCL_LOAD(CreateKernel);
        WF_OCL_LOAD(SetKernelArg);
        WF_OCL_LOAD(CreateBuffer);
        WF_OCL_LOAD(EnqueueWriteBuffer);
        WF_OCL_LOAD(EnqueueReadBuffer);
        WF_OCL_LOAD(EnqueueNDRangeKernel);
        WF_OCL_LOAD(Finish);
        WF_OCL_LOAD(ReleaseKernel);
        WF_OCL_LOAD(ReleaseProgram);
        WF_OCL_LOAD(ReleaseMemObject);
        WF_OCL_LOAD(ReleaseCommandQueue);
        WF_OCL_LOAD(ReleaseContext);
#undef WF_OCL_LOAD
#endif
        return true;
    }
};

struct Runtime {
    std::mutex mutex;
    bool deviceTried = false;
    bool deviceReady = false;
    bool tried = false;
    bool ready = false;
    std::string error;
    OclApi api;
    cl_platform_id platform = nullptr;
    cl_device_id device = nullptr;
    cl_context context = nullptr;
    cl_command_queue queue = nullptr;
    cl_program program = nullptr;
    cl_kernel kSwampIndices = nullptr;
    cl_kernel kEntranceDense = nullptr;
};

Runtime& runtime() {
    static Runtime rt;
    return rt;
}

std::string deviceString(const OclApi& api, cl_device_id dev, cl_device_info what) {
    size_t n = 0;
    if (api.GetDeviceInfo(dev, what, 0, nullptr, &n) != CL_SUCCESS || n == 0) return {};
    std::string out(n, '\0');
    if (api.GetDeviceInfo(dev, what, n, out.data(), &n) != CL_SUCCESS) return {};
    out.resize(n ? n - 1 : 0);
    return out;
}

template <typename T>
T deviceScalar(const OclApi& api, cl_device_id dev, cl_device_info what) {
    T value{};
    size_t n = 0;
    if (api.GetDeviceInfo(dev, what, sizeof(T), &value, &n) == CL_SUCCESS) return value;
    return T{};
}

constexpr const char* kBuildOptions =
    "-cl-std=CL1.2 -cl-fast-relaxed-math -cl-mad-enable";

std::uint64_t fnv1a(const void* data, std::size_t n) {
    const auto* p = static_cast<const unsigned char*>(data);
    std::uint64_t h = 1469598103934665603ULL;
    for (std::size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

std::filesystem::path cacheDirectory() {
    const char* base = std::getenv("LOCALAPPDATA");
    if (!base || !base[0]) base = std::getenv("TEMP");
    if (!base || !base[0]) return {};
    return std::filesystem::path(base) / "PillerBean" / "WitchFinder" / "opencl-cache";
}

std::string programCacheKey(const OclApi& api, cl_device_id dev) {
    std::uint64_t h = fnv1a(kJava263OpenClKernelSource, std::strlen(kJava263OpenClKernelSource));
    const std::string meta =
        std::string(kBuildOptions) + "|" + deviceString(api, dev, CL_DEVICE_NAME) + "|" +
        deviceString(api, dev, CL_DEVICE_VENDOR) + "|" +
        deviceString(api, dev, CL_DRIVER_VERSION) + "|" +
        deviceString(api, dev, CL_DEVICE_OPENCL_C_VERSION);
    const std::uint64_t hm = fnv1a(meta.data(), meta.size());
    h ^= hm + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(h));
    return buf;
}

bool readCacheFile(const std::filesystem::path& p, std::vector<unsigned char>& out) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(p, ec)) return false;
    std::ifstream f(p, std::ios::binary);
    if (!f) return false;
    f.seekg(0, std::ios::end);
    const std::streamoff n = f.tellg();
    if (n <= 0 || n > 64 * 1024 * 1024) return false;
    out.resize(static_cast<std::size_t>(n));
    f.seekg(0, std::ios::beg);
    f.read(reinterpret_cast<char*>(out.data()), n);
    return f.good();
}

void writeCacheFile(const std::filesystem::path& p, const std::vector<unsigned char>& data) {
    if (data.empty() || p.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(p.parent_path(), ec);
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f) return;
    f.write(reinterpret_cast<const char*>(data.data()),
            static_cast<std::streamsize>(data.size()));
}

bool ensureDevice(std::string* err) {
    Runtime& rt = runtime();
    if (rt.deviceTried) {
        if (!rt.deviceReady) *err = rt.error;
        return rt.deviceReady;
    }
    rt.deviceTried = true;
    const char* disableEnv = std::getenv("WF_GPU_DISABLE");
    if (disableEnv && disableEnv[0] != '0') {
        rt.error = "GPU disabled by WF_GPU_DISABLE";
        return false;
    }
    if (!rt.api.load(&rt.error)) return false;
    cl_uint np = 0;
    if (rt.api.GetPlatformIDs(0, nullptr, &np) != CL_SUCCESS || np == 0) {
        rt.error = "no OpenCL platform";
        return false;
    }
    std::vector<cl_platform_id> platforms(np);
    if (rt.api.GetPlatformIDs(np, platforms.data(), nullptr) != CL_SUCCESS) {
        rt.error = "clGetPlatformIDs failed";
        return false;
    }
    bool found = false;
    for (cl_platform_id p : platforms) {
        cl_uint nd = 0;
        if (rt.api.GetDeviceIDs(p, CL_DEVICE_TYPE_GPU, 0, nullptr, &nd) == CL_SUCCESS && nd > 0) {
            std::vector<cl_device_id> ds(nd);
            if (rt.api.GetDeviceIDs(p, CL_DEVICE_TYPE_GPU, nd, ds.data(), nullptr) == CL_SUCCESS) {
                rt.platform = p;
                rt.device = ds[0];
                found = true;
                break;
            }
        }
    }
    if (!found) {
        rt.error = "no OpenCL GPU device";
        return false;
    }
    rt.deviceReady = true;
    return true;
}

bool ensureRuntime(std::string* err) {
    Runtime& rt = runtime();
    if (rt.tried) {
        if (!rt.ready) *err = rt.error;
        return rt.ready;
    }
    rt.tried = true;
    if (!ensureDevice(&rt.error)) {
        *err = rt.error;
        return false;
    }
    cl_int e = 0;
    rt.context = rt.api.CreateContext(nullptr, 1, &rt.device, nullptr, nullptr, &e);
    if (!rt.context) {
        rt.error = "clCreateContext failed (" + std::to_string(e) + ")";
        return false;
    }
    rt.queue = rt.api.CreateCommandQueue(rt.context, rt.device, 0, &e);
    if (!rt.queue) {
        rt.error = "clCreateCommandQueue failed (" + std::to_string(e) + ")";
        return false;
    }
    // Compiled-binary cache: source compile takes ~1.5 s on the target GPU;
    // loading the cached executable cuts warm-process first-search latency.
    const std::string cacheKey = programCacheKey(rt.api, rt.device);
    std::filesystem::path cachePath;
    if (const auto dir = cacheDirectory(); !dir.empty())
        cachePath = dir / (cacheKey + ".bin");
    bool programReady = false;
    if (!cachePath.empty()) {
        std::vector<unsigned char> cached;
        if (readCacheFile(cachePath, cached)) {
            const unsigned char* bins[1] = {cached.data()};
            const size_t lens[1] = {cached.size()};
            cl_int status = CL_SUCCESS;
            cl_program prog = rt.api.CreateProgramWithBinary(
                rt.context, 1, &rt.device, lens, bins, &status, &e);
            if (prog && status == CL_SUCCESS) {
                e = rt.api.BuildProgram(prog, 1, &rt.device, kBuildOptions, nullptr, nullptr);
                if (e == CL_SUCCESS) {
                    rt.program = prog;
                    programReady = true;
                } else {
                    rt.api.ReleaseProgram(prog);
                }
            } else if (prog) {
                rt.api.ReleaseProgram(prog);
            }
        }
    }
    if (!programReady) {
        const char* source = kJava263OpenClKernelSource;
        const size_t length = std::strlen(source);
        rt.program = rt.api.CreateProgramWithSource(rt.context, 1, &source, &length, &e);
        if (!rt.program) {
            rt.error = "clCreateProgramWithSource failed (" + std::to_string(e) + ")";
            return false;
        }
        e = rt.api.BuildProgram(rt.program, 1, &rt.device, kBuildOptions, nullptr, nullptr);
        if (e != CL_SUCCESS) {
            size_t n = 0;
            rt.api.GetProgramBuildInfo(rt.program, rt.device, CL_PROGRAM_BUILD_LOG, 0, nullptr, &n);
            std::string log(n, '\0');
            rt.api.GetProgramBuildInfo(rt.program, rt.device, CL_PROGRAM_BUILD_LOG, n, log.data(),
                                       &n);
            if (!log.empty() && log.back() == '\0') log.pop_back();
            rt.error = "OpenCL kernel build failed: " + log;
            return false;
        }
        if (!cachePath.empty()) {
            size_t binSize = 0;
            if (rt.api.GetProgramInfo(rt.program, CL_PROGRAM_BINARY_SIZES, sizeof(binSize),
                                      &binSize, nullptr) == CL_SUCCESS &&
                binSize > 0 && binSize <= 64 * 1024 * 1024) {
                std::vector<unsigned char> bin(binSize);
                unsigned char* ptr = bin.data();
                if (rt.api.GetProgramInfo(rt.program, CL_PROGRAM_BINARIES, sizeof(ptr), &ptr,
                                          nullptr) == CL_SUCCESS) {
                    writeCacheFile(cachePath, bin);
                }
            }
        }
    }
    rt.kSwampIndices = rt.api.CreateKernel(rt.program, "swamp_indices", &e);
    if (!rt.kSwampIndices) {
        rt.error = "CreateKernel(swamp_indices) failed";
        return false;
    }
    rt.kEntranceDense = rt.api.CreateKernel(rt.program, "entrance_dense_collect", &e);
    if (!rt.kEntranceDense) {
        rt.error = "CreateKernel(entrance_dense_collect) failed";
        return false;
    }
    rt.ready = true;
    return true;
}

DeviceInfo deviceInfoFromRuntime() {
    DeviceInfo d;
    Runtime& rt = runtime();
    if (!rt.deviceReady) {
        d.error = rt.error.empty() ? "not initialized" : rt.error;
        return d;
    }
    d.available = true;
    d.name = deviceString(rt.api, rt.device, CL_DEVICE_NAME);
    d.vendor = deviceString(rt.api, rt.device, CL_DEVICE_VENDOR);
    d.driver = deviceString(rt.api, rt.device, CL_DRIVER_VERSION);
    d.deviceVersion = deviceString(rt.api, rt.device, CL_DEVICE_OPENCL_C_VERSION);
    d.fp64 = deviceScalar<cl_device_fp_config>(rt.api, rt.device, CL_DEVICE_DOUBLE_FP_CONFIG) != 0;
    d.computeUnits = deviceScalar<cl_uint>(rt.api, rt.device, CL_DEVICE_MAX_COMPUTE_UNITS);
    d.globalMemoryBytes = deviceScalar<cl_ulong>(rt.api, rt.device, CL_DEVICE_GLOBAL_MEM_SIZE);
    return d;
}

struct NoisePack {
    std::vector<int> counts;
    std::vector<unsigned char> perm;
    std::vector<double> off;
    std::vector<double> freq;
    std::vector<float> vf;
    bool build(std::uint64_t seed, const std::vector<const char*>& ids, std::string* err) {
        nz263_init(seed);
        const size_t n = ids.size();
        counts.assign(n, 0);
        perm.assign(n * kMaxNoiseLayers * 2 * 256, 0);
        off.assign(n * kMaxNoiseLayers * 2 * 3, 0.0);
        freq.assign(n * kMaxNoiseLayers, 0.0);
        vf.assign(n * kMaxNoiseLayers, 0.0f);
        for (size_t i = 0; i < n; ++i) {
            const int layers = nz263_export_layers(
                ids[i], kMaxNoiseLayers, perm.data() + i * kMaxNoiseLayers * 2 * 256,
                off.data() + i * kMaxNoiseLayers * 2 * 3, freq.data() + i * kMaxNoiseLayers,
                vf.data() + i * kMaxNoiseLayers);
            if (layers < 1) {
                *err = std::string("nz263_export_layers failed for ") + ids[i];
                return false;
            }
            counts[i] = layers;
        }
        return true;
    }
};

struct Buffers {
    cl_mem climatePerm = nullptr;
    cl_mem climateOff = nullptr;
    cl_mem climateFreq = nullptr;
    cl_mem climateVf = nullptr;
    cl_mem climateCounts = nullptr;
    cl_mem cavePerm = nullptr;
    cl_mem caveOff = nullptr;
    cl_mem caveFreq = nullptr;
    cl_mem caveVf = nullptr;
    cl_mem caveCounts = nullptr;
    cl_mem swampIdx = nullptr;
    cl_mem swampCount = nullptr;
    cl_mem pairs = nullptr;
    cl_mem pairCount = nullptr;

    void release(const OclApi& api) {
        cl_mem* all[] = {&climatePerm, &climateOff, &climateFreq, &climateVf, &climateCounts,
                         &cavePerm, &caveOff, &caveFreq, &caveVf, &caveCounts,
                         &swampIdx, &swampCount, &pairs, &pairCount};
        for (cl_mem* m : all) {
            if (*m) api.ReleaseMemObject(*m);
            *m = nullptr;
        }
    }
};

cl_mem makeBuffer(const OclApi& api, cl_context ctx, cl_mem_flags flags, size_t bytes,
                  const void* data, cl_int* err) {
    return api.CreateBuffer(ctx, flags, bytes, const_cast<void*>(data), err);
}

#define WF_CLCHK(expr)                                                        \
    do {                                                                      \
        const cl_int _e = (expr);                                             \
        if (_e != CL_SUCCESS) {                                               \
            *errp = std::string("OpenCL error ") + std::to_string(_e) +        \
                    " at " + __FILE__ + ":" + std::to_string(__LINE__);        \
            return false;                                                     \
        }                                                                     \
    } while (0)

bool buildNoiseBuffers(const OclApi& api, cl_context ctx, Buffers& b, std::uint64_t seed,
                       std::string* errp) {
    NoisePack climate, cave;
    if (!climate.build(seed,
                       {"offset", "temperature", "vegetation", "continentalness", "erosion", "ridge"},
                       errp))
        return false;
    if (!cave.build(seed,
                    {"cave_entrance", "spaghetti_roughness_modulator", "spaghetti_roughness",
                     "spaghetti_3d_rarity", "spaghetti_3d_1", "spaghetti_3d_2",
                     "spaghetti_3d_thickness"},
                    errp))
        return false;
    cl_int e = 0;
    b.climatePerm = makeBuffer(api, ctx, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR, climate.perm.size(),
                               climate.perm.data(), &e);
    WF_CLCHK(e);
    b.climateOff = makeBuffer(api, ctx, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                              climate.off.size() * sizeof(double), climate.off.data(), &e);
    WF_CLCHK(e);
    b.climateFreq = makeBuffer(api, ctx, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                               climate.freq.size() * sizeof(double), climate.freq.data(), &e);
    WF_CLCHK(e);
    b.climateVf = makeBuffer(api, ctx, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                             climate.vf.size() * sizeof(float), climate.vf.data(), &e);
    WF_CLCHK(e);
    b.climateCounts = makeBuffer(api, ctx, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                                 climate.counts.size() * sizeof(int), climate.counts.data(), &e);
    WF_CLCHK(e);
    b.cavePerm = makeBuffer(api, ctx, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR, cave.perm.size(),
                            cave.perm.data(), &e);
    WF_CLCHK(e);
    b.caveOff = makeBuffer(api, ctx, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                           cave.off.size() * sizeof(double), cave.off.data(), &e);
    WF_CLCHK(e);
    b.caveFreq = makeBuffer(api, ctx, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                            cave.freq.size() * sizeof(double), cave.freq.data(), &e);
    WF_CLCHK(e);
    b.caveVf = makeBuffer(api, ctx, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                          cave.vf.size() * sizeof(float), cave.vf.data(), &e);
    WF_CLCHK(e);
    b.caveCounts = makeBuffer(api, ctx, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                              cave.counts.size() * sizeof(int), cave.counts.data(), &e);
    WF_CLCHK(e);
    return true;
}

} // namespace

DeviceInfo probeDevice() {
    Runtime& rt = runtime();
    std::lock_guard<std::mutex> lock(rt.mutex);
    std::string err;
    ensureDevice(&err);
    return deviceInfoFromRuntime();
}

DeviceInfo probe() {
    Runtime& rt = runtime();
    std::lock_guard<std::mutex> lock(rt.mutex);
    std::string err;
    ensureRuntime(&err);
    DeviceInfo info = deviceInfoFromRuntime();
    if (!rt.ready) info.error = rt.error;
    return info;
}

ScreenResult screenSwampHutCandidates(std::uint64_t seed,
                                      std::int64_t minGx, std::int64_t maxGx,
                                      std::int64_t minGz, std::int64_t maxGz,
                                      const std::atomic<bool>* cancelRequested,
                                      const ProgressFn& onProgress,
                                      bool applyEntranceFilter) {
    ScreenResult out;
    if (minGx > maxGx || minGz > maxGz) {
        out.ok = true;
        return out;
    }
    const std::int64_t gxCount = maxGx - minGx + 1;
    const std::int64_t gzCount = maxGz - minGz + 1;
    out.totalGrid = gxCount * gzCount;
    const auto started = std::chrono::steady_clock::now();

    Runtime& rt = runtime();
    std::lock_guard<std::mutex> lock(rt.mutex);
    std::string errStorage;
    std::string* errp = &errStorage;
    if (!ensureRuntime(errp)) {
        out.error = errStorage;
        return out;
    }
    const OclApi& api = rt.api;
    const auto runScreen = [&]() -> bool {
        Buffers bufs;
        struct Cleanup {
            const OclApi& api;
            Buffers& b;
            ~Cleanup() { b.release(api); }
        } cleanup{api, bufs};
        if (!buildNoiseBuffers(api, rt.context, bufs, seed, errp)) return false;

        const std::size_t maxChunkCands =
            static_cast<std::size_t>(kChunk) * static_cast<std::size_t>(kChunk);
        cl_int e = 0;
        bufs.swampIdx = api.CreateBuffer(rt.context, CL_MEM_READ_WRITE,
                                         maxChunkCands * sizeof(cl_uint), nullptr, &e);
        WF_CLCHK(e);
        bufs.swampCount = api.CreateBuffer(rt.context, CL_MEM_READ_WRITE, sizeof(cl_uint), nullptr, &e);
        WF_CLCHK(e);
        bufs.pairs = api.CreateBuffer(rt.context, CL_MEM_READ_WRITE,
                                      maxChunkCands * 2 * sizeof(cl_uint), nullptr, &e);
        WF_CLCHK(e);
        bufs.pairCount = api.CreateBuffer(rt.context, CL_MEM_READ_WRITE, sizeof(cl_uint), nullptr, &e);
        WF_CLCHK(e);

    const std::uint64_t seedArg = seed;
    const cl_int applyEntranceArg = applyEntranceFilter ? 1 : 0;
    int localX = 4, localY = 8;
    if (const char* localEnv = std::getenv("WF_GPU_LOCAL")) {
        int lx = 0, ly = 0;
        if (std::sscanf(localEnv, "%d %d", &lx, &ly) == 2 && lx >= 1 && ly >= 1 &&
            lx * ly <= 256) {
            localX = lx;
            localY = ly;
        }
    }
        std::uint64_t swampTotal = 0;
        std::uint64_t entranceTotal = 0;
        bool cancelled = false;
        for (std::int64_t gz0 = minGz; gz0 <= maxGz && !cancelled; gz0 += kChunk) {
            const std::int64_t h = std::min<std::int64_t>(kChunk, maxGz - gz0 + 1);
            for (std::int64_t gx0 = minGx; gx0 <= maxGx && !cancelled; gx0 += kChunk) {
            if (cancelRequested && cancelRequested->load(std::memory_order_relaxed)) {
                cancelled = true;
                break;
            }
            const std::int64_t w = std::min<std::int64_t>(kChunk, maxGx - gx0 + 1);
            const cl_uint cw = static_cast<cl_uint>(w);
            const cl_uint chh = static_cast<cl_uint>(h);
            const cl_int gxi = static_cast<cl_int>(gx0);
            const cl_int gzi = static_cast<cl_int>(gz0);
            const cl_uint zero = 0;
            WF_CLCHK(api.EnqueueWriteBuffer(rt.queue, bufs.swampCount, CL_TRUE, 0, sizeof(cl_uint),
                                            &zero, 0, nullptr, nullptr));
            WF_CLCHK(api.EnqueueWriteBuffer(rt.queue, bufs.pairCount, CL_TRUE, 0, sizeof(cl_uint),
                                            &zero, 0, nullptr, nullptr));
            WF_CLCHK(api.SetKernelArg(rt.kSwampIndices, 0, sizeof(seedArg), &seedArg));
            WF_CLCHK(api.SetKernelArg(rt.kSwampIndices, 1, sizeof(gxi), &gxi));
            WF_CLCHK(api.SetKernelArg(rt.kSwampIndices, 2, sizeof(gzi), &gzi));
            WF_CLCHK(api.SetKernelArg(rt.kSwampIndices, 3, sizeof(cw), &cw));
            WF_CLCHK(api.SetKernelArg(rt.kSwampIndices, 4, sizeof(chh), &chh));
            WF_CLCHK(api.SetKernelArg(rt.kSwampIndices, 5, sizeof(cl_mem), &bufs.climatePerm));
            WF_CLCHK(api.SetKernelArg(rt.kSwampIndices, 6, sizeof(cl_mem), &bufs.climateOff));
            WF_CLCHK(api.SetKernelArg(rt.kSwampIndices, 7, sizeof(cl_mem), &bufs.climateFreq));
            WF_CLCHK(api.SetKernelArg(rt.kSwampIndices, 8, sizeof(cl_mem), &bufs.climateVf));
            WF_CLCHK(api.SetKernelArg(rt.kSwampIndices, 9, sizeof(cl_mem), &bufs.climateCounts));
            WF_CLCHK(api.SetKernelArg(rt.kSwampIndices, 10, sizeof(cl_mem), &bufs.swampIdx));
            WF_CLCHK(api.SetKernelArg(rt.kSwampIndices, 11, sizeof(cl_mem), &bufs.swampCount));
            size_t gsw[2] = {static_cast<size_t>((w + localX - 1) / localX * localX),
                             static_cast<size_t>((h + localY - 1) / localY * localY)};
            size_t lsw[2] = {static_cast<size_t>(localX), static_cast<size_t>(localY)};
            WF_CLCHK(api.EnqueueNDRangeKernel(rt.queue, rt.kSwampIndices, 2, nullptr, gsw, lsw, 0,
                                              nullptr, nullptr));
            cl_uint nSwamp = 0;
            WF_CLCHK(api.EnqueueReadBuffer(rt.queue, bufs.swampCount, CL_TRUE, 0, sizeof(cl_uint),
                                           &nSwamp, 0, nullptr, nullptr));
            swampTotal += nSwamp;
            cl_uint nEnt = 0;
            if (nSwamp > 0) {
                WF_CLCHK(api.SetKernelArg(rt.kEntranceDense, 0, sizeof(seedArg), &seedArg));
                WF_CLCHK(api.SetKernelArg(rt.kEntranceDense, 1, sizeof(gxi), &gxi));
                WF_CLCHK(api.SetKernelArg(rt.kEntranceDense, 2, sizeof(gzi), &gzi));
                WF_CLCHK(api.SetKernelArg(rt.kEntranceDense, 3, sizeof(cw), &cw));
                WF_CLCHK(api.SetKernelArg(rt.kEntranceDense, 4, sizeof(nSwamp), &nSwamp));
                WF_CLCHK(api.SetKernelArg(rt.kEntranceDense, 5, sizeof(applyEntranceArg),
                                          &applyEntranceArg));
                WF_CLCHK(api.SetKernelArg(rt.kEntranceDense, 6, sizeof(cl_mem), &bufs.swampIdx));
                WF_CLCHK(api.SetKernelArg(rt.kEntranceDense, 7, sizeof(cl_mem), &bufs.cavePerm));
                WF_CLCHK(api.SetKernelArg(rt.kEntranceDense, 8, sizeof(cl_mem), &bufs.caveOff));
                WF_CLCHK(api.SetKernelArg(rt.kEntranceDense, 9, sizeof(cl_mem), &bufs.caveFreq));
                WF_CLCHK(api.SetKernelArg(rt.kEntranceDense, 10, sizeof(cl_mem), &bufs.caveVf));
                WF_CLCHK(api.SetKernelArg(rt.kEntranceDense, 11, sizeof(cl_mem), &bufs.caveCounts));
                WF_CLCHK(api.SetKernelArg(rt.kEntranceDense, 12, sizeof(cl_mem), &bufs.pairs));
                WF_CLCHK(api.SetKernelArg(rt.kEntranceDense, 13, sizeof(cl_mem), &bufs.pairCount));
                const size_t nRounded = (static_cast<size_t>(nSwamp) + 63) / 64 * 64;
                size_t gd[1] = {nRounded};
                size_t ld[1] = {64};
                WF_CLCHK(api.EnqueueNDRangeKernel(rt.queue, rt.kEntranceDense, 1, nullptr, gd, ld,
                                                  0, nullptr, nullptr));
                WF_CLCHK(api.EnqueueReadBuffer(rt.queue, bufs.pairCount, CL_TRUE, 0, sizeof(cl_uint),
                                               &nEnt, 0, nullptr, nullptr));
            }
            entranceTotal += nEnt;
            if (nEnt > 0) {
                std::vector<cl_uint> pairs(static_cast<size_t>(nEnt) * 2);
                WF_CLCHK(api.EnqueueReadBuffer(rt.queue, bufs.pairs, CL_TRUE, 0,
                                               pairs.size() * sizeof(cl_uint), pairs.data(), 0,
                                               nullptr, nullptr));
                out.candidates.reserve(out.candidates.size() + nEnt);
                for (cl_uint k = 0; k < nEnt; ++k) {
                    const auto cx = static_cast<std::int32_t>(pairs[static_cast<size_t>(k) * 2]);
                    const auto cz = static_cast<std::int32_t>(pairs[static_cast<size_t>(k) * 2 + 1]);
                    out.candidates.emplace_back(cx, cz);
                }
            }
                out.scannedGrid += w * h;
                if (onProgress) onProgress(out.scannedGrid, out.totalGrid);
            }
        }
        out.swampCount = static_cast<std::int64_t>(swampTotal);
        out.entranceCount = static_cast<std::int64_t>(entranceTotal);
        out.cancelled = cancelled;
        return true;
    };
    if (!runScreen()) {
        out.error = errStorage;
        return out;
    }
    out.ok = true;
    out.screenSeconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
    return out;
}

#undef WF_CLCHK

} // namespace witchfinder::java263::gpu
