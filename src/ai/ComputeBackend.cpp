#include "ComputeBackend.h"

#include "ComputeKernels.cl.h"
#include "KernelSource.h"  // generato da CMake: const char* kKernelSource

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <thread>

#ifdef _WIN32
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  define PH_CL_CALL __stdcall
#else
#  include <dlfcn.h>
#  define PH_CL_CALL
#endif

namespace ph {

const char* computeModeLabel(ComputeBackend::Mode m) {
    switch (m) {
        case ComputeBackend::Mode::Auto: return "Automatica";
        case ComputeBackend::Mode::Cpu: return "Solo CPU";
        case ComputeBackend::Mode::Gpu: return "GPU (OpenCL)";
    }
    return "";
}

// ------------------------------------------------------------------ OpenCL minimale (API 1.2)

namespace {
using cl_int = int32_t;
using cl_uint = uint32_t;
using cl_ulong = uint64_t;
using cl_bitfield = cl_ulong;
using cl_device_type = cl_bitfield;
using cl_mem_flags = cl_bitfield;
using cl_platform_id = struct _cl_platform_id*;
using cl_device_id = struct _cl_device_id*;
using cl_context = struct _cl_context*;
using cl_command_queue = struct _cl_command_queue*;
using cl_program = struct _cl_program*;
using cl_kernel = struct _cl_kernel*;
using cl_mem = struct _cl_mem*;
using cl_event = struct _cl_event*;

constexpr cl_int CL_SUCCESS = 0;
constexpr cl_device_type CL_DEVICE_TYPE_CPU = 1 << 1;
constexpr cl_device_type CL_DEVICE_TYPE_GPU = 1 << 2;
constexpr cl_device_type CL_DEVICE_TYPE_ALL = 0xFFFFFFFF;
constexpr cl_uint CL_DEVICE_TYPE_INFO = 0x1000;
constexpr cl_uint CL_DEVICE_NAME = 0x102B;
constexpr cl_uint CL_PROGRAM_BUILD_LOG = 0x1183;
constexpr cl_mem_flags CL_MEM_READ_ONLY = 1 << 2;
constexpr cl_mem_flags CL_MEM_WRITE_ONLY = 1 << 1;
constexpr cl_mem_flags CL_MEM_COPY_HOST_PTR = 1 << 5;
constexpr cl_uint CL_TRUE = 1;

struct Api {
    cl_int(PH_CL_CALL* GetPlatformIDs)(cl_uint, cl_platform_id*, cl_uint*);
    cl_int(PH_CL_CALL* GetDeviceIDs)(cl_platform_id, cl_device_type, cl_uint, cl_device_id*, cl_uint*);
    cl_int(PH_CL_CALL* GetDeviceInfo)(cl_device_id, cl_uint, size_t, void*, size_t*);
    cl_context(PH_CL_CALL* CreateContext)(const intptr_t*, cl_uint, const cl_device_id*, void*, void*, cl_int*);
    cl_command_queue(PH_CL_CALL* CreateCommandQueue)(cl_context, cl_device_id, cl_bitfield, cl_int*);
    cl_program(PH_CL_CALL* CreateProgramWithSource)(cl_context, cl_uint, const char**, const size_t*, cl_int*);
    cl_int(PH_CL_CALL* BuildProgram)(cl_program, cl_uint, const cl_device_id*, const char*, void*, void*);
    cl_int(PH_CL_CALL* GetProgramBuildInfo)(cl_program, cl_device_id, cl_uint, size_t, void*, size_t*);
    cl_kernel(PH_CL_CALL* CreateKernel)(cl_program, const char*, cl_int*);
    cl_mem(PH_CL_CALL* CreateBuffer)(cl_context, cl_mem_flags, size_t, void*, cl_int*);
    cl_int(PH_CL_CALL* SetKernelArg)(cl_kernel, cl_uint, size_t, const void*);
    cl_int(PH_CL_CALL* EnqueueNDRangeKernel)(cl_command_queue, cl_kernel, cl_uint, const size_t*, const size_t*,
                                             const size_t*, cl_uint, const cl_event*, cl_event*);
    cl_int(PH_CL_CALL* EnqueueReadBuffer)(cl_command_queue, cl_mem, cl_uint, size_t, size_t, void*, cl_uint,
                                          const cl_event*, cl_event*);
    cl_int(PH_CL_CALL* Finish)(cl_command_queue);
    cl_int(PH_CL_CALL* ReleaseMemObject)(cl_mem);
    cl_int(PH_CL_CALL* ReleaseKernel)(cl_kernel);
    cl_int(PH_CL_CALL* ReleaseProgram)(cl_program);
    cl_int(PH_CL_CALL* ReleaseCommandQueue)(cl_command_queue);
    cl_int(PH_CL_CALL* ReleaseContext)(cl_context);
};

void* openLibrary() {
#ifdef _WIN32
    return reinterpret_cast<void*>(LoadLibraryA("OpenCL.dll"));
#elif defined(__APPLE__)
    return dlopen("/System/Library/Frameworks/OpenCL.framework/OpenCL", RTLD_NOW);
#else
    void* h = dlopen("libOpenCL.so.1", RTLD_NOW);
    return h ? h : dlopen("libOpenCL.so", RTLD_NOW);
#endif
}

void* symbol(void* lib, const char* name) {
#ifdef _WIN32
    return reinterpret_cast<void*>(GetProcAddress(reinterpret_cast<HMODULE>(lib), name));
#else
    return dlsym(lib, name);
#endif
}

template <class F>
bool load(void* lib, F& fn, const char* name) {
    fn = reinterpret_cast<F>(symbol(lib, name));
    return fn != nullptr;
}

// Buffer OpenCL rilasciato automaticamente.
struct MemGuard {
    const Api* api;
    cl_mem mem = nullptr;
    ~MemGuard() {
        if (mem) api->ReleaseMemObject(mem);
    }
};
}  // namespace

struct ComputeBackend::Impl {
    void* lib = nullptr;
    Api api{};
    cl_context ctx = nullptr;
    cl_command_queue queue = nullptr;
    cl_program program = nullptr;
    cl_kernel kCandidates = nullptr;
    cl_kernel kLightMap = nullptr;
    cl_device_id device = nullptr;
};

ComputeBackend& ComputeBackend::instance() {
    static ComputeBackend backend;
    return backend;
}

ComputeBackend::~ComputeBackend() {
    if (!impl_) return;
    const Api& a = impl_->api;
    if (impl_->kCandidates) a.ReleaseKernel(impl_->kCandidates);
    if (impl_->kLightMap) a.ReleaseKernel(impl_->kLightMap);
    if (impl_->program) a.ReleaseProgram(impl_->program);
    if (impl_->queue) a.ReleaseCommandQueue(impl_->queue);
    if (impl_->ctx) a.ReleaseContext(impl_->ctx);
    delete impl_;
}

bool ComputeBackend::gpuAvailable() {
    if (!initTried_) {
        initTried_ = true;
        ready_ = initOpenCl();
    }
    return ready_;
}

std::string ComputeBackend::gpuDeviceName() { return gpuAvailable() ? deviceName_ : std::string(); }
bool ComputeBackend::gpuIsRealGpu() { return gpuAvailable() && realGpu_; }

bool ComputeBackend::initOpenCl() {
    impl_ = new Impl;
    impl_->lib = openLibrary();
    if (!impl_->lib) {
        error_ = "driver OpenCL non trovato";
        return false;
    }
    Api& a = impl_->api;
    const bool ok = load(impl_->lib, a.GetPlatformIDs, "clGetPlatformIDs") &&
                    load(impl_->lib, a.GetDeviceIDs, "clGetDeviceIDs") &&
                    load(impl_->lib, a.GetDeviceInfo, "clGetDeviceInfo") &&
                    load(impl_->lib, a.CreateContext, "clCreateContext") &&
                    load(impl_->lib, a.CreateCommandQueue, "clCreateCommandQueue") &&
                    load(impl_->lib, a.CreateProgramWithSource, "clCreateProgramWithSource") &&
                    load(impl_->lib, a.BuildProgram, "clBuildProgram") &&
                    load(impl_->lib, a.GetProgramBuildInfo, "clGetProgramBuildInfo") &&
                    load(impl_->lib, a.CreateKernel, "clCreateKernel") &&
                    load(impl_->lib, a.CreateBuffer, "clCreateBuffer") &&
                    load(impl_->lib, a.SetKernelArg, "clSetKernelArg") &&
                    load(impl_->lib, a.EnqueueNDRangeKernel, "clEnqueueNDRangeKernel") &&
                    load(impl_->lib, a.EnqueueReadBuffer, "clEnqueueReadBuffer") &&
                    load(impl_->lib, a.Finish, "clFinish") && load(impl_->lib, a.ReleaseMemObject, "clReleaseMemObject") &&
                    load(impl_->lib, a.ReleaseKernel, "clReleaseKernel") &&
                    load(impl_->lib, a.ReleaseProgram, "clReleaseProgram") &&
                    load(impl_->lib, a.ReleaseCommandQueue, "clReleaseCommandQueue") &&
                    load(impl_->lib, a.ReleaseContext, "clReleaseContext");
    if (!ok) {
        error_ = "driver OpenCL incompleto";
        return false;
    }
    cl_platform_id platforms[8];
    cl_uint np = 0;
    if (a.GetPlatformIDs(8, platforms, &np) != CL_SUCCESS || np == 0) {
        error_ = "nessuna piattaforma OpenCL";
        return false;
    }
    // Preferisce una GPU; in mancanza accetta qualunque dispositivo OpenCL.
    for (cl_device_type wanted : {CL_DEVICE_TYPE_GPU, CL_DEVICE_TYPE_ALL}) {
        for (cl_uint p = 0; p < std::min<cl_uint>(np, 8) && !impl_->device; ++p) {
            cl_device_id dev = nullptr;
            cl_uint nd = 0;
            if (a.GetDeviceIDs(platforms[p], wanted, 1, &dev, &nd) == CL_SUCCESS && nd > 0) impl_->device = dev;
        }
        if (impl_->device) break;
    }
    if (!impl_->device) {
        error_ = "nessun dispositivo OpenCL";
        return false;
    }
    char name[256] = {0};
    a.GetDeviceInfo(impl_->device, CL_DEVICE_NAME, sizeof name - 1, name, nullptr);
    deviceName_ = name;
    cl_device_type type = 0;
    a.GetDeviceInfo(impl_->device, CL_DEVICE_TYPE_INFO, sizeof type, &type, nullptr);
    realGpu_ = (type & CL_DEVICE_TYPE_GPU) != 0;

    cl_int err = 0;
    impl_->ctx = a.CreateContext(nullptr, 1, &impl_->device, nullptr, nullptr, &err);
    if (err != CL_SUCCESS) {
        error_ = "creazione del contesto OpenCL fallita";
        return false;
    }
    impl_->queue = a.CreateCommandQueue(impl_->ctx, impl_->device, 0, &err);
    if (err != CL_SUCCESS) {
        error_ = "creazione della coda OpenCL fallita";
        return false;
    }
    const char* src = kKernelSource;
    impl_->program = a.CreateProgramWithSource(impl_->ctx, 1, &src, nullptr, &err);
    if (err != CL_SUCCESS || a.BuildProgram(impl_->program, 1, &impl_->device, "-cl-fast-relaxed-math", nullptr, nullptr) != CL_SUCCESS) {
        char log[2048] = {0};
        if (impl_->program)
            a.GetProgramBuildInfo(impl_->program, impl_->device, CL_PROGRAM_BUILD_LOG, sizeof log - 1, log, nullptr);
        error_ = std::string("compilazione del kernel fallita: ") + log;
        return false;
    }
    impl_->kCandidates = a.CreateKernel(impl_->program, "evaluate_candidates", &err);
    if (err != CL_SUCCESS) return error_ = "kernel evaluate_candidates mancante", false;
    impl_->kLightMap = a.CreateKernel(impl_->program, "light_map", &err);
    if (err != CL_SUCCESS) return error_ = "kernel light_map mancante", false;
    return true;
}

bool ComputeBackend::useGpu(size_t workItems) {
    switch (mode_) {
        case Mode::Cpu: return false;
        case Mode::Gpu: return gpuAvailable();
        case Mode::Auto:
            // Per pochi elementi il trasferimento verso la GPU costa più del calcolo.
            return workItems >= 20000 && gpuAvailable() && realGpu_;
    }
    return false;
}

// ------------------------------------------------------------------ valutazione candidati

void ComputeBackend::evaluateCandidates(const std::vector<double>& params, const std::vector<double>& cand,
                                        std::vector<double>& out) {
    const size_t count = cand.size() / 5;
    out.assign(count * 2, 0.0);
    if (useGpu(count) && gpuEvaluate(params, cand, out)) {
        lastUsed_ = "GPU: " + deviceName_;
        return;
    }
    lastUsed_ = "CPU";
    for (size_t i = 0; i < count; ++i) {
        const double* c = &cand[i * 5];
        double err = 0;
        out[i * 2] = ph_candidate_cost(params.data(), c[0], c[1], c[2], c[3], c[4], &err);
        out[i * 2 + 1] = err;
    }
}

bool ComputeBackend::gpuEvaluate(const std::vector<double>& params, const std::vector<double>& cand,
                                 std::vector<double>& out) {
    const Api& a = impl_->api;
    const int count = static_cast<int>(cand.size() / 5);
    if (count == 0) return true;
    std::vector<float> p(params.begin(), params.end()), c(cand.begin(), cand.end()), o(count * 2);
    // Gli "infiniti" diventano numeri grandi rappresentabili in float.
    for (auto& v : p) v = std::min(v, 1e30f);
    cl_int err = 0;
    MemGuard bp{&a, a.CreateBuffer(impl_->ctx, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR, p.size() * 4, p.data(), &err)};
    MemGuard bc{&a, a.CreateBuffer(impl_->ctx, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR, c.size() * 4, c.data(), &err)};
    MemGuard bo{&a, a.CreateBuffer(impl_->ctx, CL_MEM_WRITE_ONLY, o.size() * 4, nullptr, &err)};
    if (!bp.mem || !bc.mem || !bo.mem) return false;
    cl_kernel k = impl_->kCandidates;
    a.SetKernelArg(k, 0, sizeof(cl_mem), &bp.mem);
    a.SetKernelArg(k, 1, sizeof(cl_mem), &bc.mem);
    a.SetKernelArg(k, 2, sizeof(cl_mem), &bo.mem);
    a.SetKernelArg(k, 3, sizeof(int), &count);
    const size_t global = static_cast<size_t>(count);
    if (a.EnqueueNDRangeKernel(impl_->queue, k, 1, nullptr, &global, nullptr, 0, nullptr, nullptr) != CL_SUCCESS) return false;
    if (a.EnqueueReadBuffer(impl_->queue, bo.mem, CL_TRUE, 0, o.size() * 4, o.data(), 0, nullptr, nullptr) != CL_SUCCESS)
        return false;
    for (size_t i = 0; i < o.size(); ++i) out[i] = o[i];
    return true;
}

// ------------------------------------------------------------------ mappa della luce

void ComputeBackend::lightMap(const std::vector<double>& lights, double ambientLux, double originX, double originY,
                              double metersPerPixel, int width, int height, std::vector<float>& out) {
    out.assign(static_cast<size_t>(width) * height, 0.0f);
    if (width <= 0 || height <= 0) return;
    if (useGpu(out.size()) &&
        gpuLightMap(lights, ambientLux, originX, originY, metersPerPixel, width, height, out)) {
        lastUsed_ = "GPU: " + deviceName_;
        return;
    }
    lastUsed_ = "CPU";
    const int count = static_cast<int>(lights.size() / L_STRIDE);
    const unsigned threads = std::max(1u, std::min(8u, std::thread::hardware_concurrency()));
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < threads; ++t) {
        pool.emplace_back([&, t] {
            for (int py = static_cast<int>(t); py < height; py += static_cast<int>(threads)) {
                const double y = originY + py * metersPerPixel;
                for (int px = 0; px < width; ++px) {
                    const double x = originX + px * metersPerPixel;
                    const double lux = ambientLux + ph_point_lux(lights.data(), count, x, y);
                    out[static_cast<size_t>(py) * width + px] = static_cast<float>(std::log2(lux / 2.5));
                }
            }
        });
    }
    for (auto& th : pool) th.join();
}

bool ComputeBackend::gpuLightMap(const std::vector<double>& lights, double ambientLux, double originX,
                                 double originY, double metersPerPixel, int width, int height, std::vector<float>& out) {
    const Api& a = impl_->api;
    std::vector<float> l(lights.begin(), lights.end());
    if (l.empty()) l.assign(L_STRIDE, 0.0f);
    const int count = static_cast<int>(lights.size() / L_STRIDE);
    cl_int err = 0;
    MemGuard bl{&a, a.CreateBuffer(impl_->ctx, CL_MEM_READ_ONLY | CL_MEM_COPY_HOST_PTR, l.size() * 4, l.data(), &err)};
    MemGuard bo{&a, a.CreateBuffer(impl_->ctx, CL_MEM_WRITE_ONLY, out.size() * 4, nullptr, &err)};
    if (!bl.mem || !bo.mem) return false;
    const float amb = static_cast<float>(ambientLux), ox = static_cast<float>(originX), oy = static_cast<float>(originY),
                mpp = static_cast<float>(metersPerPixel);
    cl_kernel k = impl_->kLightMap;
    a.SetKernelArg(k, 0, sizeof(cl_mem), &bl.mem);
    a.SetKernelArg(k, 1, sizeof(int), &count);
    a.SetKernelArg(k, 2, sizeof(float), &amb);
    a.SetKernelArg(k, 3, sizeof(float), &ox);
    a.SetKernelArg(k, 4, sizeof(float), &oy);
    a.SetKernelArg(k, 5, sizeof(float), &mpp);
    a.SetKernelArg(k, 6, sizeof(int), &width);
    a.SetKernelArg(k, 7, sizeof(int), &height);
    a.SetKernelArg(k, 8, sizeof(cl_mem), &bo.mem);
    const size_t global[2] = {static_cast<size_t>(width), static_cast<size_t>(height)};
    if (a.EnqueueNDRangeKernel(impl_->queue, k, 2, nullptr, global, nullptr, 0, nullptr, nullptr) != CL_SUCCESS) return false;
    return a.EnqueueReadBuffer(impl_->queue, bo.mem, CL_TRUE, 0, out.size() * 4, out.data(), 0, nullptr, nullptr) ==
           CL_SUCCESS;
}

}  // namespace ph
