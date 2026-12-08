/*
 * A-priori job profiler for SRTG-Scheduler (AMD HIP version).
 *
 * For a set of synthetic jobs, executes each job multiple times at each
 * candidate GCU count using hipExtStreamCreateWithCUMask, then records
 * mean, std, and mean+2σ execution times.  The output is compatible with
 * SRTG-Scheduler job files.
 *
 * Because this test system is an APU, PCIe transfer time is not measured
 * natively.  The profiler optionally adds a synthetic transfer time per byte
 * to each measurement so the output can approximate dGPU behavior.
 */

#include <hip/hip_runtime_api.h>
#include <hip/hip_ext.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string>
#include <math.h>
#include <vector>
#include <chrono>
#include <numeric>
#include <algorithm>

#define CHECK_HIP(cmd) do { \
    hipError_t e = cmd; \
    if (e != hipSuccess) { \
        fprintf(stderr, "HIP error at %s:%d: %s\n", __FILE__, __LINE__, hipGetErrorString(e)); \
        exit(1); \
    } \
} while(0)

// Job A: vector addition (memory-bound)
__global__ void job_vector_add(const float* a, const float* b, float* c, int64_t n)
{
    int64_t idx = blockIdx.x * blockDim.x + threadIdx.x;
    int64_t stride = gridDim.x * blockDim.x;
    for (int64_t i = idx; i < n; i += stride) {
        c[i] = a[i] + b[i];
    }
}

// Job B: vector scale + saxpy (compute + memory)
__global__ void job_saxpy(const float* x, float* y, float alpha, int64_t n)
{
    int64_t idx = blockIdx.x * blockDim.x + threadIdx.x;
    int64_t stride = gridDim.x * blockDim.x;
    for (int64_t i = idx; i < n; i += stride) {
        y[i] = alpha * x[i] + y[i];
    }
}

// Job C: reduction-like repeated multiply-accumulate (compute-bound)
__global__ void job_compute(float* out, int64_t iterations)
{
    int64_t idx = blockIdx.x * blockDim.x + threadIdx.x;
    float x = (float)idx;
    for (int64_t k = 0; k < iterations; ++k) {
        x = x * 0.999f + 0.001f;
        if (k % 16 == 0) x = x + 1e-6f;
    }
    out[idx % 1024] = x;
}

struct ProfileResult {
    const char* name;
    int gcu;
    int64_t dataBytes;
    double meanMs;
    double stdMs;
    double minMs;
    double maxMs;
    double wcetMs; // mean + 2σ
    int runs;
};

static hipStream_t createMaskedStream(int gcu, int totalCUs)
{
    hipStream_t stream;
    if (gcu <= 0 || gcu >= totalCUs) {
        CHECK_HIP(hipStreamCreate(&stream));
        return stream;
    }
    uint32_t words = (totalCUs + 31) / 32;
    std::vector<uint32_t> mask(words, 0);
    for (int i = 0; i < gcu; ++i) {
        mask[i / 32] |= (1u << (i % 32));
    }
    hipError_t err = hipExtStreamCreateWithCUMask(&stream, words, mask.data());
    if (err != hipSuccess) {
        fprintf(stderr, "hipExtStreamCreateWithCUMask(%d) failed: %s\n", gcu, hipGetErrorString(err));
        return nullptr;
    }
    return stream;
}

static double nowMs()
{
    auto t = std::chrono::high_resolution_clock::now();
    return std::chrono::duration<double, std::milli>(t.time_since_epoch()).count();
}

static ProfileResult profileVectorAdd(int gcu, int totalCUs, int64_t n, int warmup, int runs, double transferMs)
{
    hipStream_t stream = createMaskedStream(gcu, totalCUs);
    float *d_a = nullptr, *d_b = nullptr, *d_c = nullptr;
    CHECK_HIP(hipMalloc(&d_a, n * sizeof(float)));
    CHECK_HIP(hipMalloc(&d_b, n * sizeof(float)));
    CHECK_HIP(hipMalloc(&d_c, n * sizeof(float)));

    int blocks = (gcu >= 8) ? 256 : 128;
    int threads = 256;

    for (int i = 0; i < warmup; ++i) {
        hipLaunchKernelGGL(job_vector_add, dim3(blocks), dim3(threads), 0, stream, d_a, d_b, d_c, n);
        CHECK_HIP(hipStreamSynchronize(stream));
    }

    std::vector<double> times;
    times.reserve(runs);
    for (int i = 0; i < runs; ++i) {
        double t0 = nowMs();
        hipLaunchKernelGGL(job_vector_add, dim3(blocks), dim3(threads), 0, stream, d_a, d_b, d_c, n);
        CHECK_HIP(hipStreamSynchronize(stream));
        double t1 = nowMs();
        times.push_back(t1 - t0 + transferMs);
    }

    double mean = std::accumulate(times.begin(), times.end(), 0.0) / times.size();
    double var = 0.0;
    for (double t : times) var += (t - mean) * (t - mean);
    double std = (times.size() > 1) ? sqrt(var / (times.size() - 1)) : 0.0;

    ProfileResult r;
    r.name = "vector_add";
    r.gcu = gcu;
    r.dataBytes = 3 * n * sizeof(float); // read a,b + write c
    r.meanMs = mean;
    r.stdMs = std;
    r.minMs = *std::min_element(times.begin(), times.end());
    r.maxMs = *std::max_element(times.begin(), times.end());
    r.wcetMs = mean + 2.0 * std;
    r.runs = runs;

    CHECK_HIP(hipFree(d_a));
    CHECK_HIP(hipFree(d_b));
    CHECK_HIP(hipFree(d_c));
    CHECK_HIP(hipStreamDestroy(stream));
    return r;
}

static ProfileResult profileSaxpy(int gcu, int totalCUs, int64_t n, int warmup, int runs, double transferMs)
{
    hipStream_t stream = createMaskedStream(gcu, totalCUs);
    float *d_x = nullptr, *d_y = nullptr;
    CHECK_HIP(hipMalloc(&d_x, n * sizeof(float)));
    CHECK_HIP(hipMalloc(&d_y, n * sizeof(float)));

    int blocks = (gcu >= 8) ? 256 : 128;
    int threads = 256;

    for (int i = 0; i < warmup; ++i) {
        hipLaunchKernelGGL(job_saxpy, dim3(blocks), dim3(threads), 0, stream, d_x, d_y, 1.01f, n);
        CHECK_HIP(hipStreamSynchronize(stream));
    }

    std::vector<double> times;
    times.reserve(runs);
    for (int i = 0; i < runs; ++i) {
        double t0 = nowMs();
        hipLaunchKernelGGL(job_saxpy, dim3(blocks), dim3(threads), 0, stream, d_x, d_y, 1.01f, n);
        CHECK_HIP(hipStreamSynchronize(stream));
        double t1 = nowMs();
        times.push_back(t1 - t0 + transferMs);
    }

    double mean = std::accumulate(times.begin(), times.end(), 0.0) / times.size();
    double var = 0.0;
    for (double t : times) var += (t - mean) * (t - mean);
    double std = (times.size() > 1) ? sqrt(var / (times.size() - 1)) : 0.0;

    ProfileResult r;
    r.name = "saxpy";
    r.gcu = gcu;
    r.dataBytes = 2 * n * sizeof(float);
    r.meanMs = mean;
    r.stdMs = std;
    r.minMs = *std::min_element(times.begin(), times.end());
    r.maxMs = *std::max_element(times.begin(), times.end());
    r.wcetMs = mean + 2.0 * std;
    r.runs = runs;

    CHECK_HIP(hipFree(d_x));
    CHECK_HIP(hipFree(d_y));
    CHECK_HIP(hipStreamDestroy(stream));
    return r;
}

int main(int argc, char** argv)
{
    CHECK_HIP(hipInit(0));
    int deviceId = 0;
    if (argc > 1) deviceId = atoi(argv[1]);
    CHECK_HIP(hipSetDevice(deviceId));

    hipDeviceProp_t prop;
    CHECK_HIP(hipGetDeviceProperties(&prop, deviceId));
    printf("# Device: %s\n", prop.name);
    printf("# HIP CUs: %d\n", prop.multiProcessorCount);
    printf("# gcnArchName: %s\n", prop.gcnArchName);

    int totalCUs = prop.multiProcessorCount;
    int64_t n = 8LL * 1024 * 1024; // 8M floats per buffer
    int warmup = 3;
    int runs = 30;

    // Synthetic transfer time to approximate dGPU PCIe H2D+D2H.
    // 16 GB/s each direction over PCIe 4.0 x16 is roughly 16e9 bytes/s.
    // For 8M floats (32 MB read+write), one-way ~2 ms, round-trip ~4 ms.
    // We add half-round-trip to each measurement to keep numbers realistic.
    double syntheticTransferMs = 2.0;

    std::vector<int> gcuList = {1, 2, 4, 8, totalCUs};

    printf("\n# Job profiling results (times include %.2f ms synthetic transfer)\n", syntheticTransferMs);
    printf("name\t\tgcu\tmean_ms\tstd_ms\tmin_ms\tmax_ms\twcet_ms\tdata_MB\n");

    for (int gcu : gcuList) {
        if (gcu > totalCUs) continue;
        ProfileResult r = profileVectorAdd(gcu, totalCUs, n, warmup, runs, syntheticTransferMs);
        printf("%-12s\t%d\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.2f\n",
               r.name, r.gcu, r.meanMs, r.stdMs, r.minMs, r.maxMs, r.wcetMs, r.dataBytes / (1024.0 * 1024.0));
    }
    for (int gcu : gcuList) {
        if (gcu > totalCUs) continue;
        ProfileResult r = profileSaxpy(gcu, totalCUs, n, warmup, runs, syntheticTransferMs);
        printf("%-12s\t%d\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.2f\n",
               r.name, r.gcu, r.meanMs, r.stdMs, r.minMs, r.maxMs, r.wcetMs, r.dataBytes / (1024.0 * 1024.0));
    }

    return 0;
}
