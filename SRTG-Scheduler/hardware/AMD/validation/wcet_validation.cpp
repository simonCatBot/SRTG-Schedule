/*
 * WCET model validation for SRTG-Scheduler.
 * Measures execution time of sample jobs at fixed GCU counts,
 * computes mean + 2σ, and validates concurrent execution on disjoint CU masks.
 */

#include <hip/hip_runtime_api.h>
#include <hip/hip_ext.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <vector>
#include <chrono>
#include <numeric>
#include <cmath>
#include <string>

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
        fprintf(stderr, "hipExtStreamCreateWithCUMask(%d) failed: %s\n", numCUs, hipGetErrorString(err));
        return nullptr;
    }
    return stream;
}

static std::vector<double> measureKernel(
    hipStream_t stream,
    void (*kernel)(const float*, const float*, float*, int64_t),
    float* d_a, float* d_b, float* d_c,
    int64_t n, int blocks, int threads,
    int warmup, int runs)
{
    for (int i = 0; i < warmup; ++i) {
        hipLaunchKernelGGL(kernel, dim3(blocks), dim3(threads), 0, stream, d_a, d_b, d_c, n);
        CHECK_HIP(hipStreamSynchronize(stream));
    }
    std::vector<double> times;
    times.reserve(runs);
    for (int i = 0; i < runs; ++i) {
        auto t0 = std::chrono::high_resolution_clock::now();
        hipLaunchKernelGGL(kernel, dim3(blocks), dim3(threads), 0, stream, d_a, d_b, d_c, n);
        CHECK_HIP(hipStreamSynchronize(stream));
        auto t1 = std::chrono::high_resolution_clock::now();
        times.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    }
    return times;
}

static void printStats(const char* label, const std::vector<double>& times)
{
    double mean = std::accumulate(times.begin(), times.end(), 0.0) / times.size();
    double var = 0.0;
    for (double t : times) var += (t - mean) * (t - mean);
    double std = (times.size() > 1) ? sqrt(var / (times.size() - 1)) : 0.0;
    double min_t = *std::min_element(times.begin(), times.end());
    double max_t = *std::max_element(times.begin(), times.end());
    double wcet = mean + 2.0 * std;
    printf("%s\tn=%zu\tmean=%.3f\tstd=%.3f\tmin=%.3f\tmax=%.3f\tmean+2σ=%.3f ms\n",
           label, times.size(), mean, std, min_t, max_t, wcet);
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
    printf("Total CUs (HIP): %d\n", prop.multiProcessorCount);
    printf("gcnArchName: %s\n", prop.gcnArchName);

    int totalCUs = prop.multiProcessorCount;
    const int64_t n = 16LL * 1024 * 1024; // 16M floats = 64 MB per buffer
    const int threads = 256;
    const int blocks = 256;
    const int warmup = 3;
    const int runs = 30;

    float *d_a = nullptr, *d_b = nullptr, *d_c = nullptr;
    CHECK_HIP(hipMalloc(&d_a, n * sizeof(float)));
    CHECK_HIP(hipMalloc(&d_b, n * sizeof(float)));
    CHECK_HIP(hipMalloc(&d_c, n * sizeof(float)));

    printf("\n=== Job A: vector_add execution time vs GCU count ===\n");
    std::vector<int> cuCounts = {1, 2, 4, 8, totalCUs};
    for (int cu : cuCounts) {
        hipStream_t stream = createMaskedStream(cu, totalCUs);
        if (!stream) continue;
        char label[64];
        snprintf(label, sizeof(label), "%d CUs", cu);
        auto times = measureKernel(stream, vector_add, d_a, d_b, d_c, n, blocks, threads, warmup, runs);
        printStats(label, times);
        CHECK_HIP(hipStreamDestroy(stream));
    }

    printf("\n=== Concurrent execution on disjoint CU masks ===\n");
    int cuA = totalCUs / 2;
    int cuB = totalCUs - cuA;
    hipStream_t streamA = createMaskedStream(cuA, totalCUs);
    hipStream_t streamB = createMaskedStream(cuB, totalCUs);
    if (!streamA || !streamB) {
        fprintf(stderr, "Failed to create concurrent streams\n");
        return 1;
    }

    float *d_x = nullptr, *d_y = nullptr, *d_z = nullptr;
    CHECK_HIP(hipMalloc(&d_x, n * sizeof(float)));
    CHECK_HIP(hipMalloc(&d_y, n * sizeof(float)));
    CHECK_HIP(hipMalloc(&d_z, n * sizeof(float)));

    std::vector<double> sequential, concurrent;
    for (int i = 0; i < warmup; ++i) {
        hipLaunchKernelGGL(vector_add, dim3(blocks), dim3(threads), 0, streamA, d_a, d_b, d_c, n);
        CHECK_HIP(hipStreamSynchronize(streamA));
        hipLaunchKernelGGL(vector_scale, dim3(blocks), dim3(threads), 0, streamB, d_x, d_y, 1.01f, n);
        CHECK_HIP(hipStreamSynchronize(streamB));
    }
    for (int i = 0; i < runs; ++i) {
        // sequential
        auto t0 = std::chrono::high_resolution_clock::now();
        hipLaunchKernelGGL(vector_add, dim3(blocks), dim3(threads), 0, streamA, d_a, d_b, d_c, n);
        CHECK_HIP(hipStreamSynchronize(streamA));
        hipLaunchKernelGGL(vector_scale, dim3(blocks), dim3(threads), 0, streamB, d_x, d_y, 1.01f, n);
        CHECK_HIP(hipStreamSynchronize(streamB));
        auto t1 = std::chrono::high_resolution_clock::now();
        sequential.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());

        // concurrent
        t0 = std::chrono::high_resolution_clock::now();
        hipLaunchKernelGGL(vector_add, dim3(blocks), dim3(threads), 0, streamA, d_a, d_b, d_c, n);
        hipLaunchKernelGGL(vector_scale, dim3(blocks), dim3(threads), 0, streamB, d_x, d_y, 1.01f, n);
        CHECK_HIP(hipStreamSynchronize(streamA));
        CHECK_HIP(hipStreamSynchronize(streamB));
        t1 = std::chrono::high_resolution_clock::now();
        concurrent.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    }
    printStats("Sequential A then B", sequential);
    printStats("Concurrent A+B", concurrent);

    CHECK_HIP(hipFree(d_a));
    CHECK_HIP(hipFree(d_b));
    CHECK_HIP(hipFree(d_c));
    CHECK_HIP(hipFree(d_x));
    CHECK_HIP(hipFree(d_y));
    CHECK_HIP(hipFree(d_z));
    CHECK_HIP(hipStreamDestroy(streamA));
    CHECK_HIP(hipStreamDestroy(streamB));
    return 0;
}
