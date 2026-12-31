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

#include "core/gpu/java263_density_kernel.hpp"
#include "core/gpu/java263_opencl_kernel.hpp"
#include "core/gpu/java263_strict_kernel.hpp"

#include "core/worldgen/java263/biome_tree_export.h"
#include "core/worldgen/java263/java263_predictor.h"

extern "C" {
#include "noise263.h"
#include "core/worldgen/java263/rng.h"
}

namespace witchfinder::java263::gpu {
namespace {

constexpr int kMaxNoiseLayers = 9;
// 2048: UI frame pacing for long GPU searches.  A larger 8192 chunk has
// slightly higher throughput (full map 11.7 s vs 12.8 s) but each blocking
// screenSwamp dispatch is ~44 ms and starves the compositor: measured frame
// gaps p95 100 ms / 119 frames over 50 ms.  At 2048 the dispatch is ~3 ms,
// full-map total is 12.8 s and frames stay smooth (p95 25 ms, 0 frames over
// 50 ms; hover-cancel animation measured too).  Ranges with <=250M grid cells
// (up to r=3M) finish in under a second, so they keep the legacy 8192 chunk
// for full short-run throughput; WF_GPU_CHUNK still overrides both for QA
// (power of two in [256, 16384]); 16384 allocates much larger candidate
// buffers and already loses entrance throughput.
constexpr int kChunk = 2048;

// Exact finalizer programs (separate strict-FP programs; never merged into
// the fast prefilter program, whose fast-math build is not bit-exact).
constexpr const char* kStrictBuildOptions =
    "-cl-std=CL1.2 -cl-fp32-correctly-rounded-divide-sqrt";
constexpr int kDensityMaxNoiseLayers = 16;
constexpr int kDensityNoiseCount = 31;
constexpr int kBlendedLayers = 40;
// Internal batch for exact baseheight: each column's final_col output is
// 384 floats (1.5 KB), so 32768 columns = 48 MiB of device memory.  Full-map
// runs have ~105k PSL survivors, batched into 4 launches; 32768 also lets the
// 27,090-column 63-footprint pass run in one launch instead of two (the
// per-launch tail latency, ~0.1 s, is paid once).
constexpr std::size_t kBaseheightBatch = 32768;

constexpr const char* kDensityNoiseIds[kDensityNoiseCount] = {
    "offset", "temperature", "vegetation", "continentalness", "erosion", "ridge",
    "jagged", "cave_entrance", "spaghetti_roughness_modulator", "spaghetti_roughness",
    "spaghetti_3d_rarity", "spaghetti_3d_1", "spaghetti_3d_2", "spaghetti_3d_thickness",
    "spaghetti_2d_thickness", "spaghetti_2d_modulator", "spaghetti_2d", "spaghetti_2d_elevation",
    "pillar", "pillar_rareness", "pillar_thickness", "cave_layer", "cave_cheese",
    "noodle", "noodle_thickness", "noodle_ridge_a", "noodle_ridge_b",
    "aquifer_fluid_level_spread", "aquifer_fluid_level_floodedness", "aquifer_lava",
    "aquifer_barrier"
};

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

    /* Release a partially-loaded API (failed load) and reset every pointer.
     * Only valid before any OpenCL object has been created from it. */
    void unload() {
#ifdef _WIN32
        if (dll) FreeLibrary(static_cast<HMODULE>(dll));
#endif
        *this = OclApi{};
    }
};

struct TreeBuffers {
    bool loaded = false;
    cl_mem nodes = nullptr;
    cl_mem params = nullptr;
    cl_mem steps = nullptr;
    int nodeCount = 0;
    int paramCount = 0;
    int stepCount = 0;
    int order = 0;
    int distancePlus = 0;
};

struct Runtime {
    std::mutex mutex;
    bool apiLoaded = false;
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
    // Strict-FP PSL filter + exact RTree gate program.
    cl_program strictProgram = nullptr;
    cl_kernel kPslFilter = nullptr;
    cl_kernel kRtreeGate = nullptr;
    // Strict-FP exact density/baseheight program.
    cl_program densityProgram = nullptr;
    cl_kernel kFinalCol = nullptr;
    cl_kernel kFinalBase = nullptr;
    cl_kernel kFinalProbe = nullptr;

    // Seed-dependent packs, cached across the finalizer calls of one search:
    //  - strict climate pack: 6 noises, MAXL=9
    //  - density pack: 31 NormalNoise (MAXL=16) + 40 blended layers + aq rng
    bool seedReady = false;
    std::uint64_t seed = 0;
    int worldType = 0; ///< pack world type actually built: 0 default, 1 large
    cl_mem clPerm = nullptr;
    cl_mem clOff = nullptr;
    cl_mem clFreq = nullptr;
    cl_mem clVf = nullptr;
    cl_mem clCounts = nullptr;
    cl_mem dPerm = nullptr;
    cl_mem dOff = nullptr;
    cl_mem dFreq = nullptr;
    cl_mem dVf = nullptr;
    cl_mem dCounts = nullptr;
    cl_mem bPerm = nullptr;
    cl_mem bOff = nullptr;
    cl_mem bFreq = nullptr;
    cl_mem bAmp = nullptr;
    cl_mem bFudge = nullptr;
    cl_mem bStart = nullptr;
    cl_mem bCounts = nullptr;
    cl_ulong aqLo = 0;
    cl_ulong aqHi = 0;

    // RTree tables (seed-independent, lazily uploaded once per tree id).
    TreeBuffers trees[10];  // GATE263_TREE_* 0..9 (B-003 adds 18/192/194/120)

    // QA-only one-shot failure injection (WF_GPU_FAIL_RUNTIME_ONCE) consumed.
    bool runtimeFailOnceConsumed = false;
};

Runtime& runtime() {
    static Runtime rt;
    return rt;
}

// Defined after the seed-pack / tree-buffer helpers below; forward-declared
// here because the retry logic in ensureRuntime() releases partial state.
void releaseSeedPacks(Runtime& rt);
void releaseTreeBuffers(Runtime& rt, TreeBuffers& tb);
void releaseRuntimeObjects(Runtime& rt);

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

std::string programCacheKey(const OclApi& api, cl_device_id dev, const char* source,
                            const char* options) {
    std::uint64_t h = fnv1a(source, std::strlen(source));
    const std::string meta =
        std::string(options) + "|" + deviceString(api, dev, CL_DEVICE_NAME) + "|" +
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

// Caller must hold rt.mutex.  A successful enumeration is cached for the
// process; a FAILURE is never cached: the next call re-reads WF_GPU_DISABLE
// and re-runs the OpenCL platform/device queries, so "retry GPU detection"
// can recover once the cause (driver ready, eGPU attached, env cleared, ...)
// is gone.  On failure the partially-selected platform/device is cleared.
bool ensureDevice(std::string* err) {
    Runtime& rt = runtime();
    if (rt.deviceTried) {
        if (!rt.deviceReady) *err = rt.error;
        return rt.deviceReady;
    }
    rt.error.clear();
    auto fail = [&](std::string message) {
        rt.error = std::move(message);
        *err = rt.error;
        rt.deviceReady = false;
        rt.deviceTried = false;
        rt.platform = nullptr;
        rt.device = nullptr;
        return false;
    };
    const char* disableEnv = std::getenv("WF_GPU_DISABLE");
    if (disableEnv && disableEnv[0] != '0') {
        return fail("GPU disabled by WF_GPU_DISABLE");
    }
    if (!rt.apiLoaded) {
        if (!rt.api.load(&rt.error)) {
            const std::string message = rt.error;
            rt.api.unload();
            return fail(message);
        }
        rt.apiLoaded = true;
    }
    cl_uint np = 0;
    if (rt.api.GetPlatformIDs(0, nullptr, &np) != CL_SUCCESS || np == 0) {
        return fail("no OpenCL platform");
    }
    std::vector<cl_platform_id> platforms(np);
    if (rt.api.GetPlatformIDs(np, platforms.data(), nullptr) != CL_SUCCESS) {
        return fail("clGetPlatformIDs failed");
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
        return fail("no OpenCL GPU device");
    }
    rt.deviceTried = true;
    rt.deviceReady = true;
    return true;
}

// Compile one OpenCL program from source with a persistent compiled-binary
// cache.  The cache key covers the source, build options and device metadata,
// so the fast, strict (PSL/RTree) and density programs never collide.
bool buildProgramCached(const OclApi& api, cl_context context, cl_device_id device,
                        const char* source, const char* options, cl_program* outProgram,
                        std::string* err) {
    *outProgram = nullptr;
    const std::string cacheKey = programCacheKey(api, device, source, options);
    std::filesystem::path cachePath;
    if (const auto dir = cacheDirectory(); !dir.empty())
        cachePath = dir / (cacheKey + ".bin");
    cl_int e = 0;
    bool programReady = false;
    cl_program prog = nullptr;
    if (!cachePath.empty()) {
        std::vector<unsigned char> cached;
        if (readCacheFile(cachePath, cached)) {
            const unsigned char* bins[1] = {cached.data()};
            const size_t lens[1] = {cached.size()};
            cl_int status = CL_SUCCESS;
            prog = api.CreateProgramWithBinary(context, 1, &device, lens, bins, &status, &e);
            if (prog && status == CL_SUCCESS) {
                e = api.BuildProgram(prog, 1, &device, options, nullptr, nullptr);
                if (e == CL_SUCCESS) {
                    programReady = true;
                } else {
                    api.ReleaseProgram(prog);
                    prog = nullptr;
                }
            } else if (prog) {
                api.ReleaseProgram(prog);
                prog = nullptr;
            }
        }
    }
    if (!programReady) {
        const size_t length = std::strlen(source);
        prog = api.CreateProgramWithSource(context, 1, &source, &length, &e);
        if (!prog) {
            *err = "clCreateProgramWithSource failed (" + std::to_string(e) + ")";
            return false;
        }
        e = api.BuildProgram(prog, 1, &device, options, nullptr, nullptr);
        if (e != CL_SUCCESS) {
            size_t n = 0;
            api.GetProgramBuildInfo(prog, device, CL_PROGRAM_BUILD_LOG, 0, nullptr, &n);
            std::string log(n, '\0');
            api.GetProgramBuildInfo(prog, device, CL_PROGRAM_BUILD_LOG, n, log.data(), &n);
            if (!log.empty() && log.back() == '\0') log.pop_back();
            api.ReleaseProgram(prog);
            *err = "OpenCL kernel build failed: " + log;
            return false;
        }
        if (!cachePath.empty()) {
            size_t binSize = 0;
            if (api.GetProgramInfo(prog, CL_PROGRAM_BINARY_SIZES, sizeof(binSize), &binSize,
                                   nullptr) == CL_SUCCESS &&
                binSize > 0 && binSize <= 64 * 1024 * 1024) {
                std::vector<unsigned char> bin(binSize);
                unsigned char* ptr = bin.data();
                if (api.GetProgramInfo(prog, CL_PROGRAM_BINARIES, sizeof(ptr), &ptr, nullptr) ==
                    CL_SUCCESS) {
                    writeCacheFile(cachePath, bin);
                }
            }
        }
    }
    *outProgram = prog;
    return true;
}

// Caller must hold rt.mutex.  A successful build is cached for the process;
// any failure releases the partially-created OpenCL context/queue/programs/
// kernels (plus seed/tree buffers, which depend on the context), clears the
// device selection and tried/ready, so the next probe/runtime call retries
// from a fully clean state (re-reading WF_GPU_DISABLE, re-enumerating devices
// and rebuilding the runtime) instead of returning the stale first error.
bool ensureRuntime(std::string* err) {
    Runtime& rt = runtime();
    if (rt.tried) {
        if (!rt.ready) *err = rt.error;
        return rt.ready;
    }
    rt.tried = true;
    rt.error.clear();
    auto fail = [&](std::string message) {
        if (!message.empty()) rt.error = std::move(message);
        *err = rt.error;
        releaseRuntimeObjects(rt); // also clears tried/ready
        return false;
    };
    if (!ensureDevice(&rt.error)) {
        *err = rt.error;
        releaseRuntimeObjects(rt);
        return false;
    }
    cl_int e = 0;
    rt.context = rt.api.CreateContext(nullptr, 1, &rt.device, nullptr, nullptr, &e);
    if (!rt.context) {
        return fail("clCreateContext failed (" + std::to_string(e) + ")");
    }
    rt.queue = rt.api.CreateCommandQueue(rt.context, rt.device, 0, &e);
    if (!rt.queue) {
        return fail("clCreateCommandQueue failed (" + std::to_string(e) + ")");
    }
    // Compiled-binary cache: warming all three programs (fast + strict + density)
    // avoids the ~25 s cold compile on the target GPU in later processes.
    if (!buildProgramCached(rt.api, rt.context, rt.device, kJava263OpenClKernelSource,
                            kBuildOptions, &rt.program, &rt.error)) {
        return fail(rt.error);
    }
    rt.kSwampIndices = rt.api.CreateKernel(rt.program, "swamp_indices", &e);
    if (!rt.kSwampIndices) {
        return fail("CreateKernel(swamp_indices) failed");
    }
    rt.kEntranceDense = rt.api.CreateKernel(rt.program, "entrance_dense_collect", &e);
    if (!rt.kEntranceDense) {
        return fail("CreateKernel(entrance_dense_collect) failed");
    }
    if (!buildProgramCached(rt.api, rt.context, rt.device, kJava263StrictOpenClSource,
                            kStrictBuildOptions, &rt.strictProgram, &rt.error)) {
        return fail("strict program: " + rt.error);
    }
    rt.kPslFilter = rt.api.CreateKernel(rt.strictProgram, "psl_filter_pairs", &e);
    if (!rt.kPslFilter) {
        return fail("CreateKernel(psl_filter_pairs) failed");
    }
    rt.kRtreeGate = rt.api.CreateKernel(rt.strictProgram, "rtree_gate_pairs", &e);
    if (!rt.kRtreeGate) {
        return fail("CreateKernel(rtree_gate_pairs) failed");
    }
    if (!buildProgramCached(rt.api, rt.context, rt.device, kJava263DensityOpenClSource,
                            kStrictBuildOptions, &rt.densityProgram, &rt.error)) {
        return fail("density program: " + rt.error);
    }
    rt.kFinalCol = rt.api.CreateKernel(rt.densityProgram, "density_final_col", &e);
    if (!rt.kFinalCol) {
        return fail("CreateKernel(density_final_col) failed");
    }
    rt.kFinalBase = rt.api.CreateKernel(rt.densityProgram, "density_baseheight", &e);
    if (!rt.kFinalBase) {
        return fail("CreateKernel(density_baseheight) failed");
    }
    rt.kFinalProbe = rt.api.CreateKernel(rt.densityProgram, "density_final_probe", &e);
    if (!rt.kFinalProbe) {
        return fail("CreateKernel(density_final_probe) failed");
    }
    // QA-only one-shot failure injection (WF_GPU_FAIL_RUNTIME_ONCE=1): fail
    // once after the full runtime is built, so tests can prove the partial
    // OpenCL state is released and the next probe rebuilds it successfully.
    if (!rt.runtimeFailOnceConsumed) {
        const char* once = std::getenv("WF_GPU_FAIL_RUNTIME_ONCE");
        if (once && once[0] != '\0' && once[0] != '0') {
            rt.runtimeFailOnceConsumed = true;
            return fail("injected GPU runtime failure (WF_GPU_FAIL_RUNTIME_ONCE)");
        }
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
    bool build(std::uint64_t seed, const std::vector<const char*>& ids, int maxLayers,
               std::string* err) {
        nz263_init(seed);
        const size_t n = ids.size();
        counts.assign(n, 0);
        const size_t ml = static_cast<size_t>(maxLayers);
        perm.assign(n * ml * 2 * 256, 0);
        off.assign(n * ml * 2 * 3, 0.0);
        freq.assign(n * ml, 0.0);
        vf.assign(n * ml, 0.0f);
        for (size_t i = 0; i < n; ++i) {
            const int layers = nz263_export_layers(
                ids[i], maxLayers, perm.data() + i * ml * 2 * 256,
                off.data() + i * ml * 2 * 3, freq.data() + i * ml, vf.data() + i * ml);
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
                       WorldGenType worldType, std::string* errp) {
    NoisePack climate, cave;
    // LargeBiomes uses the *_large climate noises for temperature, vegetation,
    // continentalness and erosion; offset and ridge are shared.  SingleSwamp
    // and Amplified use the default climate pack (26.3: amplified terrain
    // only; its biome/climate screen is identical to default).
    const bool large = worldType == WorldGenType::LargeBiomes;
    if (!climate.build(seed,
                       {"offset",
                        large ? "temperature_large" : "temperature",
                        large ? "vegetation_large" : "vegetation",
                        large ? "continentalness_large" : "continentalness",
                        large ? "erosion_large" : "erosion",
                        "ridge"},
                       kMaxNoiseLayers, errp))
        return false;
    if (!cave.build(seed,
                    {"cave_entrance", "spaghetti_roughness_modulator", "spaghetti_roughness",
                     "spaghetti_3d_rarity", "spaghetti_3d_1", "spaghetti_3d_2",
                     "spaghetti_3d_thickness"},
                    kMaxNoiseLayers, errp))
        return false;
    cl_int e = 0;
    b.climatePerm = makeBuffer(api, ctx, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR, climate.perm.size(),
                               climate.perm.data(), &e);
    WF_CLCHK(e);
    // v0.5.4 float32 fast screen: pre-convert the climate offset/frequency
    // tables on the host and pack (f, f2) float pairs, where
    // f2 = f * (float)NZ_INPUT_FACTOR (the same expression the kernel used
    // for the f32 path).  This removes per-perlin double loads/conversions
    // and the per-layer f2 multiply; classifications are identical to the
    // double-table float32 screen.
    std::vector<float> climateOff32(climate.off.size());
    for (std::size_t i = 0; i < climate.off.size(); ++i)
        climateOff32[i] = static_cast<float>(climate.off[i]);
    std::vector<float> climateFreq2(climate.freq.size() * 2);
    const float freqFactor = static_cast<float>(1.0181268882175227);
    for (std::size_t i = 0; i < climate.freq.size(); ++i) {
        const float f = static_cast<float>(climate.freq[i]);
        climateFreq2[i * 2 + 0] = f;
        climateFreq2[i * 2 + 1] = f * freqFactor;
    }
    b.climateOff = makeBuffer(api, ctx, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                              climateOff32.size() * sizeof(float), climateOff32.data(), &e);
    WF_CLCHK(e);
    b.climateFreq = makeBuffer(api, ctx, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                               climateFreq2.size() * sizeof(float), climateFreq2.data(), &e);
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

// ---------------------------------------------------------------------------
// Exact finalizer support: seed packs, RTree upload, checked buffer/arg helpers
// ---------------------------------------------------------------------------

double secondsSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

std::size_t roundUp64(std::size_t n) { return (n + 63) / 64 * 64; }

void releaseMem(const OclApi& api, cl_mem* mem) {
    if (*mem) api.ReleaseMemObject(*mem);
    *mem = nullptr;
}

cl_mem createBufferChecked(const OclApi& api, cl_context ctx, cl_mem_flags flags,
                           std::size_t bytes, const void* data, const char* what,
                           std::string* err) {
    cl_int e = 0;
    cl_mem mem = api.CreateBuffer(ctx, flags, bytes, const_cast<void*>(data), &e);
    if (e != CL_SUCCESS || !mem) {
        if (mem) api.ReleaseMemObject(mem);
        *err = std::string("clCreateBuffer(") + what + ") failed (" + std::to_string(e) +
               ", " + std::to_string(bytes) + " bytes)";
        return nullptr;
    }
    return mem;
}

template <typename T>
bool setArgValue(const OclApi& api, cl_kernel kernel, cl_uint index, const T& value,
                 std::string* err) {
    const cl_int e = api.SetKernelArg(kernel, index, sizeof(T), &value);
    if (e != CL_SUCCESS) {
        *err = "clSetKernelArg(" + std::to_string(index) + ") failed (" + std::to_string(e) + ")";
        return false;
    }
    return true;
}

// Strict climate pack: args 4..8 of psl_filter_pairs / 2..6 of rtree_gate_pairs.
bool setClimateArgs(const OclApi& api, cl_kernel kernel, cl_uint first, const Runtime& rt,
                    std::string* err) {
    return setArgValue(api, kernel, first + 0, rt.clPerm, err) &&
           setArgValue(api, kernel, first + 1, rt.clOff, err) &&
           setArgValue(api, kernel, first + 2, rt.clFreq, err) &&
           setArgValue(api, kernel, first + 3, rt.clVf, err) &&
           setArgValue(api, kernel, first + 4, rt.clCounts, err);
}

// Density noise pack: args 0..11 of density_final_col / density_baseheight.
bool setDensityNoiseArgs(const OclApi& api, cl_kernel kernel, const Runtime& rt,
                         std::string* err) {
    return setArgValue(api, kernel, 0, rt.dPerm, err) &&
           setArgValue(api, kernel, 1, rt.dOff, err) &&
           setArgValue(api, kernel, 2, rt.dFreq, err) &&
           setArgValue(api, kernel, 3, rt.dVf, err) &&
           setArgValue(api, kernel, 4, rt.dCounts, err) &&
           setArgValue(api, kernel, 5, rt.bPerm, err) &&
           setArgValue(api, kernel, 6, rt.bOff, err) &&
           setArgValue(api, kernel, 7, rt.bFreq, err) &&
           setArgValue(api, kernel, 8, rt.bAmp, err) &&
           setArgValue(api, kernel, 9, rt.bFudge, err) &&
           setArgValue(api, kernel, 10, rt.bStart, err) &&
           setArgValue(api, kernel, 11, rt.bCounts, err);
}

// Release a small fixed set of transient cl_mem buffers on every exit path.
struct ScopedMems {
    const OclApi& api;
    cl_mem mems[8] = {};
    int count = 0;
    explicit ScopedMems(const OclApi& a) : api(a) {}
    ~ScopedMems() {
        for (int i = 0; i < count; ++i) releaseMem(api, &mems[i]);
    }
    ScopedMems(const ScopedMems&) = delete;
    ScopedMems& operator=(const ScopedMems&) = delete;
    cl_mem* slot() { return count < 8 ? &mems[count++] : nullptr; }
};

void releaseSeedPacks(Runtime& rt) {
    const OclApi& api = rt.api;
    releaseMem(api, &rt.clPerm);
    releaseMem(api, &rt.clOff);
    releaseMem(api, &rt.clFreq);
    releaseMem(api, &rt.clVf);
    releaseMem(api, &rt.clCounts);
    releaseMem(api, &rt.dPerm);
    releaseMem(api, &rt.dOff);
    releaseMem(api, &rt.dFreq);
    releaseMem(api, &rt.dVf);
    releaseMem(api, &rt.dCounts);
    releaseMem(api, &rt.bPerm);
    releaseMem(api, &rt.bOff);
    releaseMem(api, &rt.bFreq);
    releaseMem(api, &rt.bAmp);
    releaseMem(api, &rt.bFudge);
    releaseMem(api, &rt.bStart);
    releaseMem(api, &rt.bCounts);
    rt.seedReady = false;
    rt.seed = 0;
    rt.worldType = 0;
    rt.aqLo = 0;
    rt.aqHi = 0;
}

// Build and upload the seed-dependent noise packs shared by all three
// finalizer APIs: strict climate (6 noises, MAXL=9), density (31 noises,
// MAXL=16 + 40 blended layers) and the aquifer positional RNG state.
bool ensureSeedPacks(Runtime& rt, std::uint64_t seed, WorldGenType worldType,
                     std::string* err) {
    // SingleSwamp and Amplified use the default climate/density packs (only
    // LargeBiomes swaps in the *_large climate noises).  The cache key must
    // include the pack world type: default and LargeBiomes differ for one
    // seed, while Default/SingleSwamp/Amplified share one pack and may reuse
    // it.  (Amplified terrain tables/PSL live in the kernels, not the packs.)
    const bool large = worldType == WorldGenType::LargeBiomes;
    const int packWorldType = large ? 1 : 0;
    if (rt.seedReady && rt.seed == seed && rt.worldType == packWorldType) return true;
    releaseSeedPacks(rt);
    const OclApi& api = rt.api;
    NoisePack climate;
    if (!climate.build(seed,
                       {"offset",
                        large ? "temperature_large" : "temperature",
                        large ? "vegetation_large" : "vegetation",
                        large ? "continentalness_large" : "continentalness",
                        large ? "erosion_large" : "erosion",
                        "ridge"},
                       kMaxNoiseLayers, err)) {
        return false;
    }
    NoisePack density;
    std::vector<const char*> densityIds(kDensityNoiseIds,
                                        kDensityNoiseIds + kDensityNoiseCount);
    if (large) {
        // Indices 1..4 are temperature/vegetation/continentalness/erosion;
        // offset (0) and ridge (5) stay shared.  Blended layers and aquifer
        // are world-type independent.
        densityIds[1] = "temperature_large";
        densityIds[2] = "vegetation_large";
        densityIds[3] = "continentalness_large";
        densityIds[4] = "erosion_large";
    }
    if (!density.build(seed, densityIds, kDensityMaxNoiseLayers, err)) return false;

    std::vector<unsigned char> bperm(static_cast<std::size_t>(kBlendedLayers) * 256, 0);
    std::vector<double> boff(static_cast<std::size_t>(kBlendedLayers) * 3, 0.0);
    std::vector<double> bfreq(kBlendedLayers, 0.0);
    std::vector<float> bamp(kBlendedLayers, 0.0f);
    std::vector<double> bfudge(kBlendedLayers, 0.0);
    int bstart[3] = {0, 0, 0};
    int bcnt[3] = {0, 0, 0};
    const int nb = nz263_export_blended(seed, kBlendedLayers, bstart, bcnt, bperm.data(),
                                        boff.data(), bfreq.data(), bamp.data(), bfudge.data());
    if (nb != kBlendedLayers) {
        *err = "nz263_export_blended failed (" + std::to_string(nb) + ")";
        return false;
    }
    // Same derivation as aq263_init(): root factory -> createRandom("aquifer")
    // -> two nextLong values.
    std::uint64_t flo = 0, fhi = 0;
    nz263_get_root_factory(&flo, &fhi);
    xoroshiro_t factory{flo, fhi};
    xoroshiro_t rng{};
    lysh_xr_create_random(&rng, &factory, "minecraft:aquifer");
    rt.aqLo = static_cast<cl_ulong>(lysh_xr_next_long(&rng));
    rt.aqHi = static_cast<cl_ulong>(lysh_xr_next_long(&rng));

    auto upload = [&](cl_mem* slot, std::size_t bytes, const void* data, const char* what) {
        *slot = createBufferChecked(api, rt.context, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                                    bytes, data, what, err);
        return *slot != nullptr;
    };
    const bool ok =
        upload(&rt.clPerm, climate.perm.size(), climate.perm.data(), "climatePerm") &&
        upload(&rt.clOff, climate.off.size() * sizeof(double), climate.off.data(), "climateOff") &&
        upload(&rt.clFreq, climate.freq.size() * sizeof(double), climate.freq.data(),
               "climateFreq") &&
        upload(&rt.clVf, climate.vf.size() * sizeof(float), climate.vf.data(), "climateVf") &&
        upload(&rt.clCounts, climate.counts.size() * sizeof(int), climate.counts.data(),
               "climateCounts") &&
        upload(&rt.dPerm, density.perm.size(), density.perm.data(), "densityPerm") &&
        upload(&rt.dOff, density.off.size() * sizeof(double), density.off.data(), "densityOff") &&
        upload(&rt.dFreq, density.freq.size() * sizeof(double), density.freq.data(),
               "densityFreq") &&
        upload(&rt.dVf, density.vf.size() * sizeof(float), density.vf.data(), "densityVf") &&
        upload(&rt.dCounts, density.counts.size() * sizeof(int), density.counts.data(),
               "densityCounts") &&
        upload(&rt.bPerm, bperm.size(), bperm.data(), "blendedPerm") &&
        upload(&rt.bOff, boff.size() * sizeof(double), boff.data(), "blendedOff") &&
        upload(&rt.bFreq, bfreq.size() * sizeof(double), bfreq.data(), "blendedFreq") &&
        upload(&rt.bAmp, bamp.size() * sizeof(float), bamp.data(), "blendedAmp") &&
        upload(&rt.bFudge, bfudge.size() * sizeof(double), bfudge.data(), "blendedFudge") &&
        upload(&rt.bStart, sizeof(bstart), bstart, "blendedStart") &&
        upload(&rt.bCounts, sizeof(bcnt), bcnt, "blendedCount");
    if (!ok) {
        releaseSeedPacks(rt);
        return false;
    }
    rt.seed = seed;
    rt.worldType = packWorldType;
    rt.seedReady = true;
    return true;
}

void releaseTreeBuffers(Runtime& rt, TreeBuffers& tb) {
    releaseMem(rt.api, &tb.nodes);
    releaseMem(rt.api, &tb.params);
    releaseMem(rt.api, &tb.steps);
    tb.loaded = false;
    tb.nodeCount = tb.paramCount = tb.stepCount = tb.order = tb.distancePlus = 0;
}

// Release every OpenCL object created by ensureRuntime() plus the seed packs
// and RTree buffers that depend on its context, and clear the device
// selection.  Called only from the failure path, so the next ensureRuntime()
// starts from a clean slate (including a fresh platform/device enumeration).
// rt.error is left intact for the caller; safe to call when nothing was
// created yet.
void releaseRuntimeObjects(Runtime& rt) {
    releaseSeedPacks(rt);
    for (TreeBuffers& tb : rt.trees) releaseTreeBuffers(rt, tb);
    const OclApi& api = rt.api;
    auto releaseKernel = [&api](cl_kernel& k) {
        if (k && api.ReleaseKernel) api.ReleaseKernel(k);
        k = nullptr;
    };
    auto releaseProgram = [&api](cl_program& p) {
        if (p && api.ReleaseProgram) api.ReleaseProgram(p);
        p = nullptr;
    };
    releaseKernel(rt.kSwampIndices);
    releaseKernel(rt.kEntranceDense);
    releaseKernel(rt.kPslFilter);
    releaseKernel(rt.kRtreeGate);
    releaseKernel(rt.kFinalCol);
    releaseKernel(rt.kFinalBase);
    releaseKernel(rt.kFinalProbe);
    releaseProgram(rt.program);
    releaseProgram(rt.strictProgram);
    releaseProgram(rt.densityProgram);
    if (rt.queue && api.ReleaseCommandQueue) api.ReleaseCommandQueue(rt.queue);
    rt.queue = nullptr;
    if (rt.context && api.ReleaseContext) api.ReleaseContext(rt.context);
    rt.context = nullptr;
    rt.ready = false;
    rt.tried = false;
    rt.deviceReady = false;
    rt.deviceTried = false;
    rt.platform = nullptr;
    rt.device = nullptr;
}

// Upload one version's exact RTree tables (seed-independent, cached by tree id).
bool ensureTree(Runtime& rt, int tree, std::string* err) {
    if (tree < 0 || tree >= 10) {
        *err = "unsupported RTree id " + std::to_string(tree);
        return false;
    }
    TreeBuffers& tb = rt.trees[tree];
    if (tb.loaded) return true;
    BiomeTreeExport ex{};
    if (!biome263_export_tree(tree, &ex) || !ex.nodes || !ex.params || !ex.steps ||
        ex.nodeCount <= 0 || ex.paramCount <= 0 || ex.stepCount <= 0) {
        *err = "biome263_export_tree(" + std::to_string(tree) + ") failed";
        return false;
    }
    const OclApi& api = rt.api;
    tb.nodes = createBufferChecked(api, rt.context, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                                   static_cast<std::size_t>(ex.nodeCount) * 8, ex.nodes,
                                   "rtreeNodes", err);
    if (!tb.nodes) return false;
    tb.params = createBufferChecked(api, rt.context, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                                    static_cast<std::size_t>(ex.paramCount) * 2 * sizeof(int32_t),
                                    ex.params, "rtreeParams", err);
    if (!tb.params) {
        releaseTreeBuffers(rt, tb);
        return false;
    }
    tb.steps = createBufferChecked(api, rt.context, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                                   static_cast<std::size_t>(ex.stepCount) * sizeof(uint32_t),
                                   ex.steps, "rtreeSteps", err);
    if (!tb.steps) {
        releaseTreeBuffers(rt, tb);
        return false;
    }
    tb.nodeCount = ex.nodeCount;
    tb.paramCount = ex.paramCount;
    tb.stepCount = ex.stepCount;
    tb.order = ex.order;
    tb.distancePlus = ex.distancePlus;
    tb.loaded = true;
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
    // probeDevice() only checks for a device; a usable GPU also needs the
    // OpenCL context/program/kernels to build.  UI selection is gated on this
    // full preflight result.
    info.available = rt.deviceReady && rt.ready;
    if (!rt.ready) info.error = rt.error;
    return info;
}

ScreenResult screenSwampHutCandidates(std::uint64_t seed,
                                      std::int64_t minGx, std::int64_t maxGx,
                                      std::int64_t minGz, std::int64_t maxGz,
                                      const std::atomic<bool>* cancelRequested,
                                      const ProgressFn& onProgress,
                                      bool applyEntranceFilter,
                                      WorldGenType worldType) {
    ScreenResult out;
    if (minGx > maxGx || minGz > maxGz) {
        out.ok = true;
        return out;
    }
    const bool single = worldType == WorldGenType::SingleSwamp;
    const bool large = worldType == WorldGenType::LargeBiomes;
    // Amplified: 26.3 changes terrain only.  The swamp climate gate, 1.30
    // default erosion bound and entrance probes are the default ones, so
    // `large == false` / `single == false` already selects the right path.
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
        const bool dbg = std::getenv("WF_GPU_DEBUG") != nullptr;
        const auto tInit0 = std::chrono::steady_clock::now();
        Buffers bufs;
        struct Cleanup {
            const OclApi& api;
            Buffers& b;
            ~Cleanup() { b.release(api); }
        } cleanup{api, bufs};
        if (!buildNoiseBuffers(api, rt.context, bufs, seed, worldType, errp)) return false;

        int chunk = kChunk;
        if (const char* chunkEnv = std::getenv("WF_GPU_CHUNK")) {
            const int v = std::atoi(chunkEnv);
            if (v >= 256 && v <= 16384 && (v & (v - 1)) == 0) chunk = v;
        } else if (gxCount * gzCount <= 250000000LL) {
            // Short GPU runs (default / r1M / r3M): keep the larger launch;
            // frame pacing only matters once a run lasts more than ~1 s.
            chunk = 8192;
        }
        // Size the candidate buffers by the largest chunk this range can
        // actually produce (not chunk^2) so small ranges do not allocate
        // hundreds of MB of unused device memory.
        const std::int64_t wCap = std::min<std::int64_t>(chunk, gxCount);
        const std::int64_t hCap = std::min<std::int64_t>(chunk, gzCount);
        const std::size_t maxChunkCands =
            static_cast<std::size_t>(wCap) * static_cast<std::size_t>(hCap);
        // v0.5.12: entrance survivors are appended to ONE persistent device
        // buffer by a single counter that runs across chunks, so the per-chunk
        // passCount + pairs blocking readbacks disappear (3364 chunks on the
        // full map => ~0.4 s).  The in-order queue then overlaps entrance(k)
        // with swamp(k+1); only the swamp count is still read per chunk.
        // Capacity = min(grid cells, 16M pairs) for the climate-gated paths;
        // full-map runs produce ~0.66M.  SingleSwamp has no biome gate, so
        // every grid cell enters the entrance pass (~0.36% survive): the full
        // map produces ~49M survivors, hence a 64M-pair cap (and never
        // totalGrid: the full map is 13.7B cells).  An overflow is reported.
        // The kernel guards writes past the cap and the host checks the total
        // after the loop, so an unexpected candidate explosion cannot corrupt
        // memory and is reported as an error instead of truncating results.
        const std::int64_t pairCapI =
            std::min<std::int64_t>(out.totalGrid, single ? 67108864LL : 16777216LL);
        const cl_uint pairCap = static_cast<cl_uint>(std::max<std::int64_t>(pairCapI, 1));
        cl_uint zeroInit = 0;
        cl_int e = 0;
        bufs.swampIdx = api.CreateBuffer(rt.context, CL_MEM_READ_WRITE,
                                         maxChunkCands * sizeof(cl_uint), nullptr, &e);
        WF_CLCHK(e);
        bufs.swampCount = api.CreateBuffer(rt.context, CL_MEM_READ_WRITE, sizeof(cl_uint), nullptr, &e);
        WF_CLCHK(e);
        bufs.pairs = api.CreateBuffer(rt.context, CL_MEM_READ_WRITE,
                                      static_cast<std::size_t>(pairCap) * 2 * sizeof(cl_uint),
                                      nullptr, &e);
        WF_CLCHK(e);
        bufs.pairCount = api.CreateBuffer(rt.context, CL_MEM_READ_WRITE | CL_MEM_COPY_HOST_PTR,
                                          sizeof(cl_uint), &zeroInit, &e);
        WF_CLCHK(e);

    const std::uint64_t seedArg = seed;
    const cl_int applyEntranceArg = applyEntranceFilter ? 1 : 0;
    const cl_int singleArg = single ? 1 : 0;
    // Default keeps the validated 1.30 erosion upper bound; LargeBiomes can
    // exceed it, and the swamp tree only requires erosion > 0.54995, so the
    // upper bound is effectively disabled there.
    const cl_float eroMaxArg = large ? 1.0e9f : 1.30f;
    int localX = 4, localY = 8;
    if (const char* localEnv = std::getenv("WF_GPU_LOCAL")) {
        int lx = 0, ly = 0;
        if (std::sscanf(localEnv, "%d %d", &lx, &ly) == 2 && lx >= 1 && ly >= 1 &&
            lx * ly <= 256) {
            localX = lx;
            localY = ly;
        }
    }
        const double detailInitSec =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - tInit0).count();
        double detailZeroArgSec = 0.0, detailEnqSec = 0.0, detailReadSwampSec = 0.0,
               detailReadPairsSec = 0.0, detailProgSec = 0.0;
        int detailChunks = 0;
        std::uint64_t swampTotal = 0;
        std::uint64_t entranceTotal = 0;
        double swampKernelSec = 0.0;
        double entranceKernelSec = 0.0;
        const cl_uint zero = 0;
        bool cancelled = false;
        for (std::int64_t gz0 = minGz; gz0 <= maxGz && !cancelled; gz0 += chunk) {
            const std::int64_t h = std::min<std::int64_t>(chunk, maxGz - gz0 + 1);
            for (std::int64_t gx0 = minGx; gx0 <= maxGx && !cancelled; gx0 += chunk) {
            if (cancelRequested && cancelRequested->load(std::memory_order_relaxed)) {
                cancelled = true;
                break;
            }
            const auto tDetailC0 = std::chrono::steady_clock::now();
            const std::int64_t w = std::min<std::int64_t>(chunk, maxGx - gx0 + 1);
            const cl_uint cw = static_cast<cl_uint>(w);
            const cl_uint chh = static_cast<cl_uint>(h);
            const cl_int gxi = static_cast<cl_int>(gx0);
            const cl_int gzi = static_cast<cl_int>(gz0);
            // In-order queue: non-blocking zero writes are guaranteed to
            // complete before the following kernel atomic-inc's the counter.
            WF_CLCHK(api.EnqueueWriteBuffer(rt.queue, bufs.swampCount, CL_FALSE, 0, sizeof(cl_uint),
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
            WF_CLCHK(api.SetKernelArg(rt.kSwampIndices, 12, sizeof(singleArg), &singleArg));
            WF_CLCHK(api.SetKernelArg(rt.kSwampIndices, 13, sizeof(eroMaxArg), &eroMaxArg));
            size_t gsw[2] = {static_cast<size_t>((w + localX - 1) / localX * localX),
                             static_cast<size_t>((h + localY - 1) / localY * localY)};
            size_t lsw[2] = {static_cast<size_t>(localX), static_cast<size_t>(localY)};
            const auto tDetailA = std::chrono::steady_clock::now();
            detailZeroArgSec += std::chrono::duration<double>(tDetailA - tDetailC0).count();
            const auto tSwamp0 = std::chrono::steady_clock::now();
            WF_CLCHK(api.EnqueueNDRangeKernel(rt.queue, rt.kSwampIndices, 2, nullptr, gsw, lsw, 0,
                                              nullptr, nullptr));
            const auto tDetailB = std::chrono::steady_clock::now();
            detailEnqSec += std::chrono::duration<double>(tDetailB - tSwamp0).count();
            cl_uint nSwamp = 0;
            WF_CLCHK(api.EnqueueReadBuffer(rt.queue, bufs.swampCount, CL_TRUE, 0, sizeof(cl_uint),
                                           &nSwamp, 0, nullptr, nullptr));
            const auto tDetailC = std::chrono::steady_clock::now();
            detailReadSwampSec += std::chrono::duration<double>(tDetailC - tDetailB).count();
            swampKernelSec += std::chrono::duration<double>(tDetailC - tSwamp0).count();
            swampTotal += nSwamp;
            if (nSwamp > 0) {
                const auto tEnt0 = std::chrono::steady_clock::now();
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
                WF_CLCHK(api.SetKernelArg(rt.kEntranceDense, 14, sizeof(pairCap), &pairCap));
                const size_t nRounded = (static_cast<size_t>(nSwamp) + 63) / 64 * 64;
                size_t gd[1] = {nRounded};
                size_t ld[1] = {64};
                WF_CLCHK(api.EnqueueNDRangeKernel(rt.queue, rt.kEntranceDense, 1, nullptr, gd, ld,
                                                  0, nullptr, nullptr));
                // No blocking read: the entrance kernel appends to the global
                // candidate buffer and the next chunk's swamp kernel is queued
                // right behind it.
                entranceKernelSec += std::chrono::duration<double>(
                    std::chrono::steady_clock::now() - tEnt0).count();
            }
                out.scannedGrid += w * h;
                if (onProgress) onProgress(out.scannedGrid, out.totalGrid);
            ++detailChunks;
            }
        }
        // Single readback of the global entrance counter, then the candidates.
        cl_uint totalEnt = 0;
        const auto tFinal0 = std::chrono::steady_clock::now();
        WF_CLCHK(api.EnqueueReadBuffer(rt.queue, bufs.pairCount, CL_TRUE, 0, sizeof(cl_uint),
                                       &totalEnt, 0, nullptr, nullptr));
        if (totalEnt > pairCap) {
            *errp = "GPU entrance candidate buffer overflow (" + std::to_string(totalEnt) +
                    " > " + std::to_string(pairCap) + ")";
            return false;
        }
        if (totalEnt > 0) {
            std::vector<cl_uint> pairs(static_cast<std::size_t>(totalEnt) * 2);
            WF_CLCHK(api.EnqueueReadBuffer(rt.queue, bufs.pairs, CL_TRUE, 0,
                                           pairs.size() * sizeof(cl_uint), pairs.data(), 0,
                                           nullptr, nullptr));
            out.candidates.reserve(totalEnt);
            for (cl_uint k = 0; k < totalEnt; ++k) {
                out.candidates.emplace_back(
                    static_cast<std::int32_t>(pairs[static_cast<std::size_t>(k) * 2]),
                    static_cast<std::int32_t>(pairs[static_cast<std::size_t>(k) * 2 + 1]));
            }
        }
        detailReadPairsSec += std::chrono::duration<double>(std::chrono::steady_clock::now() - tFinal0).count();
        entranceTotal = totalEnt;
        if (dbg) {
            std::fprintf(stderr,
                         "gpu-screen-detail: init=%.3f zeroArg=%.3f enq=%.3f readSwamp=%.3f "
                         "readPairs=%.3f prog=%.3f chunks=%d\n",
                         detailInitSec, detailZeroArgSec, detailEnqSec, detailReadSwampSec,
                         detailReadPairsSec, detailProgSec, detailChunks);
        }
        out.swampCount = static_cast<std::int64_t>(swampTotal);
        out.entranceCount = static_cast<std::int64_t>(entranceTotal);
        out.swampKernelSeconds = swampKernelSec;
        out.entranceKernelSeconds = entranceKernelSec;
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

// ---------------------------------------------------------------------------
// Exact GPU finalizer APIs (strict-FP programs, no CPU fallback)
// ---------------------------------------------------------------------------

PslFilterResult pslFilterCandidates(std::uint64_t seed,
                                    const std::vector<std::pair<int, int>>& candidates,
                                    const std::atomic<bool>* cancelRequested,
                                    WorldGenType worldType) {
    PslFilterResult out;
    const auto started = std::chrono::steady_clock::now();
    out.inputCount = static_cast<std::int64_t>(candidates.size());
    Runtime& rt = runtime();
    std::lock_guard<std::mutex> lock(rt.mutex);
    std::string err;
    auto fail = [&](const std::string& e) {
        out.ok = false;
        out.error = e;
        out.seconds = secondsSince(started);
        return out;
    };
    const auto cancelledResult = [&]() {
        out.ok = true;
        out.cancelled = true;
        out.seconds = secondsSince(started);
        return out;
    };
    if (!ensureRuntime(&err)) return fail(err);
    const std::size_t n = candidates.size();
    if (n == 0) {
        out.ok = true;
        out.seconds = secondsSince(started);
        return out;
    }
    if (cancelRequested && cancelRequested->load(std::memory_order_relaxed))
        return cancelledResult();
    // SingleSwamp and Amplified use the default climate pack; LargeBiomes the
    // _large pack.  Only the PSL kernel tables/slide switch for Amplified.
    if (!ensureSeedPacks(rt, seed, worldType, &err)) return fail(err);
    if (n > 0xffffffffull) return fail("PSL filter input too large");

    const OclApi& api = rt.api;
    const cl_uint nu = static_cast<cl_uint>(n);
    const cl_ulong seedArg = static_cast<cl_ulong>(seed);
    const cl_int pslMin = 56;
    const cl_uint zero = 0;
    const cl_int ampArg = worldType == WorldGenType::Amplified ? 1 : 0;

    std::vector<cl_uint> inPairs(n * 2);
    for (std::size_t i = 0; i < n; ++i) {
        inPairs[i * 2 + 0] =
            static_cast<cl_uint>(static_cast<std::uint32_t>(candidates[i].first));
        inPairs[i * 2 + 1] =
            static_cast<cl_uint>(static_cast<std::uint32_t>(candidates[i].second));
    }
    ScopedMems mem(api);
    cl_mem* inBuf = mem.slot();
    cl_mem* outBuf = mem.slot();
    cl_mem* countBuf = mem.slot();
    if (!inBuf || !outBuf || !countBuf) return fail("internal buffer slot overflow");
    *inBuf = createBufferChecked(api, rt.context, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                                 inPairs.size() * sizeof(cl_uint), inPairs.data(), "pslIn", &err);
    if (!*inBuf) return fail(err);
    *outBuf = createBufferChecked(api, rt.context, CL_MEM_READ_WRITE, n * 2 * sizeof(cl_uint),
                                  nullptr, "pslOut", &err);
    if (!*outBuf) return fail(err);
    *countBuf = createBufferChecked(api, rt.context, CL_MEM_READ_WRITE, sizeof(cl_uint), nullptr,
                                    "pslCount", &err);
    if (!*countBuf) return fail(err);
    if (api.EnqueueWriteBuffer(rt.queue, *countBuf, CL_TRUE, 0, sizeof(cl_uint), &zero, 0, nullptr,
                               nullptr) != CL_SUCCESS)
        return fail("clEnqueueWriteBuffer(pslCount) failed");

    // psl_filter_pairs: 0 seed, 1 inPairs, 2 n, 3 pslMin, 4..8 climate,
    //                   9 outPairs, 10 outCount, 11 amp.
    if (!setArgValue(api, rt.kPslFilter, 0, seedArg, &err) ||
        !setArgValue(api, rt.kPslFilter, 1, *inBuf, &err) ||
        !setArgValue(api, rt.kPslFilter, 2, nu, &err) ||
        !setArgValue(api, rt.kPslFilter, 3, pslMin, &err) ||
        !setClimateArgs(api, rt.kPslFilter, 4, rt, &err) ||
        !setArgValue(api, rt.kPslFilter, 9, *outBuf, &err) ||
        !setArgValue(api, rt.kPslFilter, 10, *countBuf, &err) ||
        !setArgValue(api, rt.kPslFilter, 11, ampArg, &err))
        return fail(err);

    const size_t global = roundUp64(n);
    const size_t local = 64;
    if (api.EnqueueNDRangeKernel(rt.queue, rt.kPslFilter, 1, nullptr, &global, &local, 0, nullptr,
                                 nullptr) != CL_SUCCESS)
        return fail("clEnqueueNDRangeKernel(psl_filter_pairs) failed");
    if (api.Finish(rt.queue) != CL_SUCCESS) return fail("psl_filter_pairs execution failed");

    cl_uint passCount = 0;
    if (api.EnqueueReadBuffer(rt.queue, *countBuf, CL_TRUE, 0, sizeof(cl_uint), &passCount, 0,
                              nullptr, nullptr) != CL_SUCCESS)
        return fail("clEnqueueReadBuffer(pslCount) failed");
    if (passCount > n) return fail("psl_filter_pairs output count overflow");
    std::vector<cl_uint> outPairs(static_cast<std::size_t>(passCount) * 2);
    if (passCount > 0 &&
        api.EnqueueReadBuffer(rt.queue, *outBuf, CL_TRUE, 0, outPairs.size() * sizeof(cl_uint),
                              outPairs.data(), 0, nullptr, nullptr) != CL_SUCCESS)
        return fail("clEnqueueReadBuffer(pslPairs) failed");
    out.candidates.reserve(passCount);
    for (cl_uint i = 0; i < passCount; ++i) {
        out.candidates.emplace_back(
            static_cast<int>(static_cast<std::int32_t>(outPairs[i * 2 + 0])),
            static_cast<int>(static_cast<std::int32_t>(outPairs[i * 2 + 1])));
    }
    out.ok = true;
    out.seconds = secondsSince(started);
    if (std::getenv("WF_GPU_DEBUG")) {
        std::fprintf(stderr, "gpu-psl: in=%zu pass=%zu amp=%d sec=%.3f\n", n,
                     out.candidates.size(), (int)ampArg, out.seconds);
    }
    return out;
}

FinalProbeResult finalDensityProbe(std::uint64_t seed,
                                    const std::vector<std::pair<int, int>>& candidates,
                                    int probeY,
                                    const std::atomic<bool>* cancelRequested,
                                    WorldGenType worldType) {
    FinalProbeResult out;
    const auto started = std::chrono::steady_clock::now();
    const std::size_t n = candidates.size();
    out.pass.assign(n, 0);
    Runtime& rt = runtime();
    std::lock_guard<std::mutex> lock(rt.mutex);
    std::string err;
    auto fail = [&](const std::string& e) {
        out.ok = false;
        out.error = e;
        out.seconds = secondsSince(started);
        return out;
    };
    const auto cancelledResult = [&]() {
        out.ok = true;
        out.cancelled = true;
        out.seconds = secondsSince(started);
        return out;
    };
    if (!ensureRuntime(&err)) return fail(err);
    if (n == 0) {
        out.ok = true;
        out.seconds = secondsSince(started);
        return out;
    }
    if (cancelRequested && cancelRequested->load(std::memory_order_relaxed))
        return cancelledResult();
    if (n > 0xffffffffull) return fail("final probe input too large");
    if (probeY < -64 || probeY > 319) return fail("final probe Y out of range");
    if (!ensureSeedPacks(rt, seed, worldType, &err)) return fail(err);

    const OclApi& api = rt.api;
    const cl_uint nu = static_cast<cl_uint>(n);
    const cl_ulong seedArg = static_cast<cl_ulong>(seed);
    const cl_int probeYArg = static_cast<cl_int>(probeY);
    const cl_int ampArg = worldType == WorldGenType::Amplified ? 1 : 0;
    std::vector<cl_uint> inPairs(n * 2);
    for (std::size_t i = 0; i < n; ++i) {
        inPairs[i * 2 + 0] =
            static_cast<cl_uint>(static_cast<std::uint32_t>(candidates[i].first));
        inPairs[i * 2 + 1] =
            static_cast<cl_uint>(static_cast<std::uint32_t>(candidates[i].second));
    }
    ScopedMems mem(api);
    cl_mem* inBuf = mem.slot();
    cl_mem* passBuf = mem.slot();
    if (!inBuf || !passBuf) return fail("internal buffer slot overflow");
    *inBuf = createBufferChecked(api, rt.context, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                                 inPairs.size() * sizeof(cl_uint), inPairs.data(), "probeIn", &err);
    if (!*inBuf) return fail(err);
    *passBuf = createBufferChecked(api, rt.context, CL_MEM_READ_WRITE, n * sizeof(cl_uchar),
                                   nullptr, "probePass", &err);
    if (!*passBuf) return fail(err);

    // density_final_probe: 0..11 noise pack, 12 amp, 13 seed, 14 pairs, 15 n,
    //                       16 probeY, 17 outPass.
    if (!setDensityNoiseArgs(api, rt.kFinalProbe, rt, &err) ||
        !setArgValue(api, rt.kFinalProbe, 12, ampArg, &err) ||
        !setArgValue(api, rt.kFinalProbe, 13, seedArg, &err) ||
        !setArgValue(api, rt.kFinalProbe, 14, *inBuf, &err) ||
        !setArgValue(api, rt.kFinalProbe, 15, nu, &err) ||
        !setArgValue(api, rt.kFinalProbe, 16, probeYArg, &err) ||
        !setArgValue(api, rt.kFinalProbe, 17, *passBuf, &err))
        return fail(err);
    const size_t global = roundUp64(n);
    const size_t local = 64;
    if (api.EnqueueNDRangeKernel(rt.queue, rt.kFinalProbe, 1, nullptr, &global, &local, 0, nullptr,
                                 nullptr) != CL_SUCCESS)
        return fail("clEnqueueNDRangeKernel(density_final_probe) failed");
    if (api.Finish(rt.queue) != CL_SUCCESS) return fail("density_final_probe execution failed");
    if (api.EnqueueReadBuffer(rt.queue, *passBuf, CL_TRUE, 0, n * sizeof(cl_uchar), out.pass.data(),
                              0, nullptr, nullptr) != CL_SUCCESS)
        return fail("clEnqueueReadBuffer(probePass) failed");
    out.ok = true;
    out.seconds = secondsSince(started);
    if (std::getenv("WF_GPU_DEBUG")) {
        std::size_t pass = 0;
        for (unsigned char v : out.pass) pass += v ? 1u : 0u;
        std::fprintf(stderr, "gpu-probe: in=%zu pass=%zu probeY=%d amp=%d sec=%.3f\n", n, pass,
                     probeY, (int)ampArg, out.seconds);
    }
    return out;
}

BaseheightBatchResult baseheightColumns(std::uint64_t seed,
                                        const std::vector<std::pair<int, int>>& columns,
                                        const std::atomic<bool>* cancelRequested,
                                        WorldGenType worldType) {
    BaseheightBatchResult out;
    const auto started = std::chrono::steady_clock::now();
    const auto bd0 = started;
    const std::size_t n = columns.size();
    out.baseheights.assign(n, -64);
    Runtime& rt = runtime();
    std::lock_guard<std::mutex> lock(rt.mutex);
    const auto bdLock = std::chrono::steady_clock::now();
    std::string err;
    auto fail = [&](const std::string& e) {
        out.ok = false;
        out.error = e;
        out.seconds = secondsSince(started);
        return out;
    };
    const auto cancelledResult = [&]() {
        out.ok = true;
        out.cancelled = true;
        out.seconds = secondsSince(started);
        return out;
    };
    if (!ensureRuntime(&err)) return fail(err);
    if (n == 0) {
        out.ok = true;
        out.seconds = secondsSince(started);
        return out;
    }
    if (cancelRequested && cancelRequested->load(std::memory_order_relaxed))
        return cancelledResult();
    if (n > 0xffffffffull) return fail("baseheight input too large");
    if (!ensureSeedPacks(rt, seed, worldType, &err)) return fail(err);
    const auto bdSeed = std::chrono::steady_clock::now();

    const OclApi& api = rt.api;
    const std::size_t batch = std::min<std::size_t>(n, kBaseheightBatch);
    const cl_int ampArg = worldType == WorldGenType::Amplified ? 1 : 0;
    ScopedMems mem(api);
    cl_mem* ptsBuf = mem.slot();
    cl_mem* colBuf = mem.slot();
    cl_mem* baseBuf = mem.slot();
    if (!ptsBuf || !colBuf || !baseBuf) return fail("internal buffer slot overflow");
    *ptsBuf = createBufferChecked(api, rt.context, CL_MEM_READ_ONLY,
                                  batch * 2 * sizeof(cl_int), nullptr, "basePts", &err);
    if (!*ptsBuf) return fail(err);
    // final_col output: 384 floats per column; stays on the device and is
    // consumed by density_baseheight in the same batch.
    *colBuf = createBufferChecked(api, rt.context, CL_MEM_READ_WRITE,
                                  batch * 384 * sizeof(cl_float), nullptr, "finalCols", &err);
    if (!*colBuf) return fail(err);
    *baseBuf = createBufferChecked(api, rt.context, CL_MEM_READ_WRITE,
                                   batch * sizeof(cl_int), nullptr, "baseOut", &err);
    if (!*baseBuf) return fail(err);
    const auto bdAlloc = std::chrono::steady_clock::now();
    double bdWrite = 0.0, bdArgs = 0.0, bdEnq = 0.0, bdFinish = 0.0, bdRead = 0.0;

    std::vector<cl_int> pts(batch * 2);
    const size_t local = 64;
    for (std::size_t off = 0; off < n; off += kBaseheightBatch) {
        if (cancelRequested && cancelRequested->load(std::memory_order_relaxed))
            return cancelledResult();
        const std::size_t cnt = std::min<std::size_t>(kBaseheightBatch, n - off);
        for (std::size_t i = 0; i < cnt; ++i) {
            pts[i * 2 + 0] = static_cast<cl_int>(columns[off + i].first);
            pts[i * 2 + 1] = static_cast<cl_int>(columns[off + i].second);
        }
        const cl_uint nu = static_cast<cl_uint>(cnt);
        const auto tW0 = std::chrono::steady_clock::now();
        if (api.EnqueueWriteBuffer(rt.queue, *ptsBuf, CL_TRUE, 0, cnt * 2 * sizeof(cl_int),
                                   pts.data(), 0, nullptr, nullptr) != CL_SUCCESS)
            return fail("clEnqueueWriteBuffer(basePts) failed");
        const auto tA0 = std::chrono::steady_clock::now();
        bdWrite += std::chrono::duration<double>(tA0 - tW0).count();

        // density_final_col: 0..11 noise pack, 12 amp, 13 pts, 14 n, 15 out.
        if (!setDensityNoiseArgs(api, rt.kFinalCol, rt, &err) ||
            !setArgValue(api, rt.kFinalCol, 12, ampArg, &err) ||
            !setArgValue(api, rt.kFinalCol, 13, *ptsBuf, &err) ||
            !setArgValue(api, rt.kFinalCol, 14, nu, &err) ||
            !setArgValue(api, rt.kFinalCol, 15, *colBuf, &err))
            return fail(err);
        const auto tE0 = std::chrono::steady_clock::now();
        bdArgs += std::chrono::duration<double>(tE0 - tA0).count();
        const size_t global = roundUp64(cnt);
        if (api.EnqueueNDRangeKernel(rt.queue, rt.kFinalCol, 1, nullptr, &global, &local, 0,
                                     nullptr, nullptr) != CL_SUCCESS)
            return fail("clEnqueueNDRangeKernel(density_final_col) failed");

        // density_baseheight: 0..11 noise pack, 12 amp, 13 pts, 14 n, 15 cols,
        //                     16 aq_lo, 17 aq_hi, 18 outBase.
        if (!setDensityNoiseArgs(api, rt.kFinalBase, rt, &err) ||
            !setArgValue(api, rt.kFinalBase, 12, ampArg, &err) ||
            !setArgValue(api, rt.kFinalBase, 13, *ptsBuf, &err) ||
            !setArgValue(api, rt.kFinalBase, 14, nu, &err) ||
            !setArgValue(api, rt.kFinalBase, 15, *colBuf, &err) ||
            !setArgValue(api, rt.kFinalBase, 16, rt.aqLo, &err) ||
            !setArgValue(api, rt.kFinalBase, 17, rt.aqHi, &err) ||
            !setArgValue(api, rt.kFinalBase, 18, *baseBuf, &err))
            return fail(err);
        if (api.EnqueueNDRangeKernel(rt.queue, rt.kFinalBase, 1, nullptr, &global, &local, 0,
                                     nullptr, nullptr) != CL_SUCCESS)
            return fail("clEnqueueNDRangeKernel(density_baseheight) failed");
        const auto tF0 = std::chrono::steady_clock::now();
        bdEnq += std::chrono::duration<double>(tF0 - tE0).count();
        if (api.Finish(rt.queue) != CL_SUCCESS) return fail("density baseheight execution failed");
        const auto tR0 = std::chrono::steady_clock::now();
        bdFinish += std::chrono::duration<double>(tR0 - tF0).count();
        if (api.EnqueueReadBuffer(rt.queue, *baseBuf, CL_TRUE, 0, cnt * sizeof(cl_int),
                                  out.baseheights.data() + off, 0, nullptr, nullptr) != CL_SUCCESS)
            return fail("clEnqueueReadBuffer(baseOut) failed");
        bdRead += std::chrono::duration<double>(std::chrono::steady_clock::now() - tR0).count();
    }
    out.ok = true;
    out.seconds = secondsSince(started);
    if (std::getenv("WF_GPU_DEBUG")) {
        std::fprintf(stderr,
                     "gpu-bh: n=%zu batches=%zu amp=%d sec=%.3f | lock=%.3f seed=%.3f alloc=%.3f "
                     "write=%.3f args=%.3f enq=%.3f finish=%.3f read=%.3f\n",
                     n, (n + kBaseheightBatch - 1) / kBaseheightBatch, (int)ampArg, out.seconds,
                     std::chrono::duration<double>(bdLock - bd0).count(),
                     std::chrono::duration<double>(bdSeed - bdLock).count(),
                     std::chrono::duration<double>(bdAlloc - bdSeed).count(), bdWrite, bdArgs,
                     bdEnq, bdFinish, bdRead);
    }
    return out;
}

GateBatchResult gateCandidates(std::uint64_t seed, int versionId,
                               const std::vector<GatePoint>& points,
                               const std::atomic<bool>* cancelRequested,
                               WorldGenType worldType) {
    static_assert(sizeof(GatePoint) == 3 * sizeof(int), "GatePoint must be 3 packed ints");
    GateBatchResult out;
    const auto started = std::chrono::steady_clock::now();
    const std::size_t n = points.size();
    out.gate.assign(n, 0);
    Runtime& rt = runtime();
    std::lock_guard<std::mutex> lock(rt.mutex);
    std::string err;
    auto fail = [&](const std::string& e) {
        out.ok = false;
        out.error = e;
        out.seconds = secondsSince(started);
        return out;
    };
    const auto cancelledResult = [&]() {
        out.ok = true;
        out.cancelled = true;
        out.seconds = secondsSince(started);
        return out;
    };
    if (!ensureRuntime(&err)) return fail(err);
    if (n == 0) {
        out.ok = true;
        out.seconds = secondsSince(started);
        return out;
    }
    if (cancelRequested && cancelRequested->load(std::memory_order_relaxed))
        return cancelledResult();
    // Amplified keeps the default RTree tree and the five default climate
    // fields, but 26.3 sets its climate depth to overworld_amplified/depth
    // (offsetToDepth(amplified offset) -> `amp` in sg_climate6).  Only
    // SingleSwamp bypasses the biome gate entirely.
    if (worldType == WorldGenType::SingleSwamp) {
        // Every biome is swamp: the RTree biome gate is identically 1, so no
        // tree/kernel work is needed.
        out.gate.assign(n, 1);
        out.ok = true;
        out.seconds = secondsSince(started);
        return out;
    }
    const int tree = gateTreeForVersion(versionId);
    if (tree < 0 || tree >= 10)
        return fail("unsupported versionId for RTree gate: " + std::to_string(versionId));
    if (n > 0xffffffffull) return fail("gate input too large");
    if (!ensureSeedPacks(rt, seed, worldType, &err)) return fail(err);
    if (!ensureTree(rt, tree, &err)) return fail(err);

    const OclApi& api = rt.api;
    const cl_uint nu = static_cast<cl_uint>(n);
    std::vector<cl_int> pts(n * 3);
    for (std::size_t i = 0; i < n; ++i) {
        pts[i * 3 + 0] = static_cast<cl_int>(points[i].cx);
        pts[i * 3 + 1] = static_cast<cl_int>(points[i].cz);
        pts[i * 3 + 2] = static_cast<cl_int>(points[i].startY);
    }
    ScopedMems mem(api);
    cl_mem* ptsBuf = mem.slot();
    cl_mem* outBuf = mem.slot();
    if (!ptsBuf || !outBuf) return fail("internal buffer slot overflow");
    *ptsBuf = createBufferChecked(api, rt.context, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR,
                                  pts.size() * sizeof(cl_int), pts.data(), "gatePts", &err);
    if (!*ptsBuf) return fail(err);
    *outBuf = createBufferChecked(api, rt.context, CL_MEM_READ_WRITE, n * sizeof(cl_uchar), nullptr,
                                  "gateOut", &err);
    if (!*outBuf) return fail(err);

    // rtree_gate_pairs: 0 pts, 1 n, 2..6 climate, 7 nodes, 8 params, 9 steps,
    //                   10 stepCount, 11 order, 12 nodeCount, 13 distancePlus,
    //                   14 outGate, 15 amp (no seed argument).
    const int stepCount = rt.trees[tree].stepCount;
    const int order = rt.trees[tree].order;
    const int nodeCount = rt.trees[tree].nodeCount;
    const int distancePlus = rt.trees[tree].distancePlus;
    const cl_int ampArg = worldType == WorldGenType::Amplified ? 1 : 0;
    if (!setArgValue(api, rt.kRtreeGate, 0, *ptsBuf, &err) ||
        !setArgValue(api, rt.kRtreeGate, 1, nu, &err) ||
        !setClimateArgs(api, rt.kRtreeGate, 2, rt, &err) ||
        !setArgValue(api, rt.kRtreeGate, 7, rt.trees[tree].nodes, &err) ||
        !setArgValue(api, rt.kRtreeGate, 8, rt.trees[tree].params, &err) ||
        !setArgValue(api, rt.kRtreeGate, 9, rt.trees[tree].steps, &err) ||
        !setArgValue(api, rt.kRtreeGate, 10, stepCount, &err) ||
        !setArgValue(api, rt.kRtreeGate, 11, order, &err) ||
        !setArgValue(api, rt.kRtreeGate, 12, nodeCount, &err) ||
        !setArgValue(api, rt.kRtreeGate, 13, distancePlus, &err) ||
        !setArgValue(api, rt.kRtreeGate, 14, *outBuf, &err) ||
        !setArgValue(api, rt.kRtreeGate, 15, ampArg, &err))
        return fail(err);
    const size_t global = roundUp64(n);
    const size_t local = 64;
    if (api.EnqueueNDRangeKernel(rt.queue, rt.kRtreeGate, 1, nullptr, &global, &local, 0, nullptr,
                                 nullptr) != CL_SUCCESS)
        return fail("clEnqueueNDRangeKernel(rtree_gate_pairs) failed");
    if (api.Finish(rt.queue) != CL_SUCCESS) return fail("rtree_gate_pairs execution failed");
    if (api.EnqueueReadBuffer(rt.queue, *outBuf, CL_TRUE, 0, n * sizeof(cl_uchar),
                              out.gate.data(), 0, nullptr, nullptr) != CL_SUCCESS)
        return fail("clEnqueueReadBuffer(gateOut) failed");
    out.ok = true;
    out.seconds = secondsSince(started);
    if (std::getenv("WF_GPU_DEBUG")) {
        std::size_t pass = 0;
        for (unsigned char v : out.gate) pass += v ? 1u : 0u;
        std::fprintf(stderr, "gpu-gate: n=%zu pass=%zu sec=%.3f\n", n, pass, out.seconds);
    }
    return out;
}

} // namespace witchfinder::java263::gpu
