/*
 * ROCm CU-mask validation test for SRTG-Scheduler.
 * Creates a HIP stream with a CU mask and measures kernel execution time.
 */

#include <hip/hip_runtime_api.h>
#include <hip/hip_ext.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <vector>
#include <chrono>
#include <string.h>

#define CHECK_HIP(cmd) do { \
    hipError_t e = cmd; \
    if (e != hipSuccess) { \
        fprintf(stderr, "HIP error at %s:%d: %s\n", __FILE__, __LINE__, hipGetErrorString(e)); \
        exit(1); \
    } \
} while(0)

// Simple FP32 vector add kernel with configurable work.
__global__ void vector_add(const float* a, const float* b, float* c, int64_t n)
{
    int64_t idx = blockIdx.x * blockDim.x + threadIdx.x;
    int64_t gridSize = gridDim.x * blockDim.x;
    for (int64_t i = idx; i < n; i += gridSize) {
        c[i] = a[i] + b[i];
    }
}

// Burn kernel: repeat work many times to make execution time measurable.
__global__ void burn_kernel(float* out, int64_t iterations)
{
    int64_t idx = blockIdx.x * blockDim.x + threadIdx.x;
    float x = (float)idx;
    for (int64_t i = 0; i < iterations; ++i) {
        x = x * 0.999f + 0.001f;
        // occasional sync-like dependency to prevent complete optimization
        if (i % 16 == 0) x = x + 1e-6f;
    }
    // force writes so compiler cannot eliminate
    out[idx % 1024] = x;
}

struct RunResult {
    int numCUs;
    double meanMs;
    double stdMs;
    double minMs;
    double maxMs;
    int errorCode;
};

static hipStream_t createMaskedStream(int numCUs, int totalCUs)
{
    hipStream_t stream;
    if (numCUs <= 0 || numCUs >= totalCUs) {
        CHECK_HIP(hipStreamCreate(&stream));
        return stream;
    }

    uint32_t words = (totalCUs + 31) / 32;
    std::vector<uint32_t> mask(words, 0);
    for (int i = 0; i < numCUs; ++i) {
        mask[i / 32] |= (1u << (i % 32));
    }

    hipError_t err = hipExtStreamCreateWithCUMask(&stream, words, mask.data());
    if (err != hipSuccess) {
        fprintf(stderr, "hipExtStreamCreateWithCUMask failed for %d CUs: %s\n",
                numCUs, hipGetErrorString(err));
        return nullptr;
    }
    return stream;
}

static RunResult runTest(int numCUs, int totalCUs, int warmupRuns, int timingRuns)
{
    RunResult res = { numCUs, 0.0, 0.0, 1e9, 0.0, 0 };
    hipStream_t stream = createMaskedStream(numCUs, totalCUs);
    if (!stream) {
        res.errorCode = 1;
        return res;
    }

    const int64_t iters = 1000000LL; // 1M iterations per thread
    const size_t outElements = 1024;
    float* d_out = nullptr;
    CHECK_HIP(hipMalloc(&d_out, outElements * sizeof(float)));

    // Warmup
    for (int i = 0; i < warmupRuns; ++i) {
        hipLaunchKernelGGL(burn_kernel, dim3(160), dim3(256), 0, stream, d_out, iters);
        CHECK_HIP(hipStreamSynchronize(stream));
    }

    std::vector<double> times;
    times.reserve(timingRuns);
    for (int i = 0; i < timingRuns; ++i) {
        auto t0 = std::chrono::high_resolution_clock::now();
        hipLaunchKernelGGL(burn_kernel, dim3(160), dim3(256), 0, stream, d_out, iters);
        CHECK_HIP(hipStreamSynchronize(stream));
        auto t1 = std::chrono::high_resolution_clock::now();
        double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        times.push_back(ms);
        if (ms < res.minMs) res.minMs = ms;
        if (ms > res.maxMs) res.maxMs = ms;
    }

    double sum = 0.0;
    for (double t : times) sum += t;
    res.meanMs = sum / times.size();

    double var = 0.0;
    for (double t : times) var += (t - res.meanMs) * (t - res.meanMs);
    res.stdMs = (times.size() > 1) ? sqrt(var / (times.size() - 1)) : 0.0;

    CHECK_HIP(hipFree(d_out));
    CHECK_HIP(hipStreamDestroy(stream));
    return res;
}

int main(int argc, char** argv)
{
    CHECK_HIP(hipInit(0));
    int deviceId = 0;
    if (argc > 1) deviceId = atoi(argv[1]);
    CHECK_HIP(hipSetDevice(deviceId));

    hipDeviceProp_t prop;
    CHECK_HIP(hipGetDeviceProperties(&prop, deviceId));
    printf("Device: %s\n", prop.name);
    printf("Total CUs: %d\n", prop.multiProcessorCount);
    printf("Architecture: %s\n", prop.gcnArchName);

    int totalCUs = prop.multiProcessorCount;
    int warmupRuns = 2;
    int timingRuns = 30;

    printf("\nCU-mask execution-time validation\n");
    printf("warmup=%d, timing=%d, work=burn_kernel(iters=%lld)\n", warmupRuns, timingRuns, 100000000LL);
    printf("CUs\tmean(ms)\tstd(ms)\tmin(ms)\tmax(ms)\n");

    // Test a sweep of CU counts
    std::vector<int> cuCounts = { 1, 2, 4, 8, 10, 16, 20, 30, totalCUs };
    for (int n : cuCounts) {
        if (n > totalCUs) continue;
        RunResult r = runTest(n, totalCUs, warmupRuns, timingRuns);
        if (r.errorCode == 0) {
            printf("%d\t%.3f\t%.3f\t%.3f\t%.3f\n",
                   r.numCUs, r.meanMs, r.stdMs, r.minMs, r.maxMs);
        } else {
            printf("%d\tFAILED\n", n);
        }
    }

    return 0;
}
