/*
 * Simple ROCm CU-mask validation: vector-add with varying CU masks.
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

static double run_once(hipStream_t stream, float* d_a, float* d_b, float* d_c, int64_t n, int blocks, int threads)
{
    auto t0 = std::chrono::high_resolution_clock::now();
    hipLaunchKernelGGL(vector_add, dim3(blocks), dim3(threads), 0, stream, d_a, d_b, d_c, n);
    CHECK_HIP(hipStreamSynchronize(stream));
    auto t1 = std::chrono::high_resolution_clock::now();
    return std::chrono::duration<double, std::milli>(t1 - t0).count();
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
    printf("gcnArchName: %s\n", prop.gcnArchName);

    int totalCUs = prop.multiProcessorCount;
    const int64_t n = 16LL * 1024 * 1024; // 16M floats = 64 MB per buffer
    const int threads = 256;
    const int blocks = 256;

    float *d_a = nullptr, *d_b = nullptr, *d_c = nullptr;
    CHECK_HIP(hipMalloc(&d_a, n * sizeof(float)));
    CHECK_HIP(hipMalloc(&d_b, n * sizeof(float)));
    CHECK_HIP(hipMalloc(&d_c, n * sizeof(float)));

    int warmup = 2;
    int timing = 10;

    std::vector<int> cuCounts = {1, 2, 4, 8, 10, 16, 20, 30, totalCUs};
    printf("\nCUs\tmean(ms)\tstd(ms)\tmin(ms)\tmax(ms)\tthroughput(GB/s)\n");
    for (int cu : cuCounts) {
        if (cu > totalCUs) continue;
        hipStream_t stream = createMaskedStream(cu, totalCUs);
        if (!stream) {
            printf("%d\tFAILED\n", cu);
            continue;
        }
        for (int i = 0; i < warmup; ++i) {
            run_once(stream, d_a, d_b, d_c, n, blocks, threads);
        }
        std::vector<double> times;
        for (int i = 0; i < timing; ++i) {
            times.push_back(run_once(stream, d_a, d_b, d_c, n, blocks, threads));
        }
        double mean = std::accumulate(times.begin(), times.end(), 0.0) / times.size();
        double var = 0.0;
        for (double t : times) var += (t - mean) * (t - mean);
        double std = (times.size() > 1) ? sqrt(var / (times.size() - 1)) : 0.0;
        double min_t = *std::min_element(times.begin(), times.end());
        double max_t = *std::max_element(times.begin(), times.end());
        double gb_per_s = (3.0 * n * sizeof(float) / 1e9) / (mean / 1000.0); // read a,b + write c
        printf("%d\t%.3f\t\t%.3f\t%.3f\t%.3f\t%.2f\n", cu, mean, std, min_t, max_t, gb_per_s);
        CHECK_HIP(hipStreamDestroy(stream));
    }

    CHECK_HIP(hipFree(d_a));
    CHECK_HIP(hipFree(d_b));
    CHECK_HIP(hipFree(d_c));
    return 0;
}
