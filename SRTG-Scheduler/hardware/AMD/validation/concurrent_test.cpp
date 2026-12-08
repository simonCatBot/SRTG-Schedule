/*
 * Concurrent execution validation for SRTG-Scheduler.
 * Launches two independent jobs on disjoint CU masks and compares sequential
 * vs concurrent execution time.
 */

#include <hip/hip_runtime_api.h>
#include <hip/hip_ext.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <vector>
#include <chrono>
#include <numeric>
#include <algorithm>
#include <math.h>

#define CHECK_HIP(cmd) do { \
    hipError_t e = cmd; \
    if (e != hipSuccess) { \
        fprintf(stderr, "HIP error at %s:%d: %s\n", __FILE__, __LINE__, hipGetErrorString(e)); \
        exit(1); \
    } \
} while(0)

__global__ void vector_add(const float* a, const float* b, float* c, int64_t n)
{
    int64_t idx = blockIdx.x * blockDim.x + threadIdx.x;
    int64_t stride = gridDim.x * blockDim.x;
    for (int64_t i = idx; i < n; i += stride) {
        c[i] = a[i] + b[i];
    }
}

__global__ void vector_scale(float* out, const float* in, float scale, int64_t n)
{
    int64_t idx = blockIdx.x * blockDim.x + threadIdx.x;
    int64_t stride = gridDim.x * blockDim.x;
    for (int64_t i = idx; i < n; i += stride) {
        out[i] = in[i] * scale;
    }
}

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

static void printStats(const char* label, const std::vector<double>& times)
{
    double mean = std::accumulate(times.begin(), times.end(), 0.0) / times.size();
    double var = 0.0;
    for (double t : times) var += (t - mean) * (t - mean);
    double std = (times.size() > 1) ? sqrt(var / (times.size() - 1)) : 0.0;
    double min_t = *std::min_element(times.begin(), times.end());
    double max_t = *std::max_element(times.begin(), times.end());
    printf("%-24s mean=%.3f  std=%.3f  min=%.3f  max=%.3f  mean+2σ=%.3f ms\n",
           label, mean, std, min_t, max_t, mean + 2.0 * std);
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
    printf("# HIP CUs: %d\n\n", prop.multiProcessorCount);

    int totalCUs = prop.multiProcessorCount;
    int cuA = totalCUs / 2;
    int cuB = totalCUs - cuA;

    const int64_t n = 8LL * 1024 * 1024;
    const int blocks = 256;
    const int threads = 256;
    const int warmup = 3;
    const int runs = 20;

    float *d_a = nullptr, *d_b = nullptr, *d_c = nullptr;
    float *d_x = nullptr, *d_y = nullptr;
    CHECK_HIP(hipMalloc(&d_a, n * sizeof(float)));
    CHECK_HIP(hipMalloc(&d_b, n * sizeof(float)));
    CHECK_HIP(hipMalloc(&d_c, n * sizeof(float)));
    CHECK_HIP(hipMalloc(&d_x, n * sizeof(float)));
    CHECK_HIP(hipMalloc(&d_y, n * sizeof(float)));

    hipStream_t streamA = createMaskedStream(cuA, totalCUs);
    hipStream_t streamB = createMaskedStream(cuB, totalCUs);
    if (!streamA || !streamB) {
        fprintf(stderr, "Failed to create streams\n");
        return 1;
    }

    for (int i = 0; i < warmup; ++i) {
        hipLaunchKernelGGL(vector_add, dim3(blocks), dim3(threads), 0, streamA, d_a, d_b, d_c, n);
        hipLaunchKernelGGL(vector_scale, dim3(blocks), dim3(threads), 0, streamB, d_x, d_y, 1.01f, n);
        CHECK_HIP(hipStreamSynchronize(streamA));
        CHECK_HIP(hipStreamSynchronize(streamB));
    }

    std::vector<double> seqA, seqB, seqBoth, concBoth;
    for (int i = 0; i < runs; ++i) {
        double t0 = nowMs();
        hipLaunchKernelGGL(vector_add, dim3(blocks), dim3(threads), 0, streamA, d_a, d_b, d_c, n);
        CHECK_HIP(hipStreamSynchronize(streamA));
        double t1 = nowMs();
        seqA.push_back(t1 - t0);

        t0 = nowMs();
        hipLaunchKernelGGL(vector_scale, dim3(blocks), dim3(threads), 0, streamB, d_x, d_y, 1.01f, n);
        CHECK_HIP(hipStreamSynchronize(streamB));
        t1 = nowMs();
        seqB.push_back(t1 - t0);

        t0 = nowMs();
        hipLaunchKernelGGL(vector_add, dim3(blocks), dim3(threads), 0, streamA, d_a, d_b, d_c, n);
        CHECK_HIP(hipStreamSynchronize(streamA));
        hipLaunchKernelGGL(vector_scale, dim3(blocks), dim3(threads), 0, streamB, d_x, d_y, 1.01f, n);
        CHECK_HIP(hipStreamSynchronize(streamB));
        t1 = nowMs();
        seqBoth.push_back(t1 - t0);

        t0 = nowMs();
        hipLaunchKernelGGL(vector_add, dim3(blocks), dim3(threads), 0, streamA, d_a, d_b, d_c, n);
        hipLaunchKernelGGL(vector_scale, dim3(blocks), dim3(threads), 0, streamB, d_x, d_y, 1.01f, n);
        CHECK_HIP(hipStreamSynchronize(streamA));
        CHECK_HIP(hipStreamSynchronize(streamB));
        t1 = nowMs();
        concBoth.push_back(t1 - t0);
    }

    printf("Job A alone (%d CUs):\n", cuA);
    printStats("  A sequential", seqA);
    printf("Job B alone (%d CUs):\n", cuB);
    printStats("  B sequential", seqB);
    printf("Both jobs:\n");
    printStats("  A then B sequential", seqBoth);
    printStats("  A+B concurrent", concBoth);

    CHECK_HIP(hipFree(d_a));
    CHECK_HIP(hipFree(d_b));
    CHECK_HIP(hipFree(d_c));
    CHECK_HIP(hipFree(d_x));
    CHECK_HIP(hipFree(d_y));
    CHECK_HIP(hipStreamDestroy(streamA));
    CHECK_HIP(hipStreamDestroy(streamB));
    return 0;
}
