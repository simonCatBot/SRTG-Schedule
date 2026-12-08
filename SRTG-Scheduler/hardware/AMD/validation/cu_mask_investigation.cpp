/*
 * Deep investigation of AMD HIP CU-mask behavior and its mapping to the
 * SRTG-Scheduler "GCU" abstraction.
 *
 * Tests:
 *   - mask retrieval via hipExtStreamGetCUMask
 *   - contiguous vs. scattered single-bit masks
 *   - execution-time scaling vs. number of masked bits
 *   - whether 1 bit corresponds to one hardware compute unit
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

static hipStream_t createStreamWithMask(const std::vector<uint32_t>& mask, int totalCUs)
{
    hipStream_t stream;
    if (mask.empty()) {
        CHECK_HIP(hipStreamCreate(&stream));
        return stream;
    }
    hipError_t err = hipExtStreamCreateWithCUMask(&stream, (uint32_t)mask.size(), mask.data());
    if (err != hipSuccess) {
        fprintf(stderr, "hipExtStreamCreateWithCUMask failed: %s\n", hipGetErrorString(err));
        return nullptr;
    }
    return stream;
}

static std::vector<uint32_t> maskForBits(const std::vector<int>& bits, int totalCUs)
{
    int words = (totalCUs + 31) / 32;
    std::vector<uint32_t> mask(words, 0);
    for (int b : bits) {
        if (b >= 0 && b < totalCUs) {
            mask[b / 32] |= (1u << (b % 32));
        }
    }
    return mask;
}

static double nowMs()
{
    auto t = std::chrono::high_resolution_clock::now();
    return std::chrono::duration<double, std::milli>(t.time_since_epoch()).count();
}

static double measure(hipStream_t stream, float* d_a, float* d_b, float* d_c,
                      int64_t n, int blocks, int threads, int warmup, int runs)
{
    for (int i = 0; i < warmup; ++i) {
        hipLaunchKernelGGL(vector_add, dim3(blocks), dim3(threads), 0, stream, d_a, d_b, d_c, n);
        CHECK_HIP(hipStreamSynchronize(stream));
    }
    std::vector<double> times;
    times.reserve(runs);
    for (int i = 0; i < runs; ++i) {
        double t0 = nowMs();
        hipLaunchKernelGGL(vector_add, dim3(blocks), dim3(threads), 0, stream, d_a, d_b, d_c, n);
        CHECK_HIP(hipStreamSynchronize(stream));
        times.push_back(nowMs() - t0);
    }
    return std::accumulate(times.begin(), times.end(), 0.0) / times.size();
}

static void printMask(const char* label, const std::vector<uint32_t>& mask)
{
    printf("%s: ", label);
    for (size_t i = 0; i < mask.size(); ++i) {
        printf("0x%08x ", mask[i]);
    }
    printf("\n");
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
    printf("# HIP multiProcessorCount: %d\n", prop.multiProcessorCount);
    printf("# gcnArchName: %s\n", prop.gcnArchName);
    printf("# warpSize: %d\n", prop.warpSize);
    printf("# maxThreadsPerMultiProcessor: %d\n", prop.maxThreadsPerMultiProcessor);

    int totalCUs = prop.multiProcessorCount;
    int words = (totalCUs + 31) / 32;
    printf("# CU-mask words needed: %d\n\n", words);

    // 1. Verify mask retrieval
    printf("=== Mask retrieval test ===\n");
    {
        std::vector<uint32_t> mask = maskForBits({0, 1, 2, 3}, totalCUs);
        printMask("Requested (bits 0-3)", mask);
        hipStream_t stream = createStreamWithMask(mask, totalCUs);
        if (stream) {
            std::vector<uint32_t> retrieved(words, 0);
            CHECK_HIP(hipExtStreamGetCUMask(stream, words, retrieved.data()));
            printMask("Retrieved", retrieved);
            CHECK_HIP(hipStreamDestroy(stream));
        }
    }

    // 2. Single-bit masks: test each bit individually
    printf("\n=== Single-bit mask timing (scattered bits) ===\n");
    printf("bit\tmean_ms\n");
    const int64_t n = 8LL * 1024 * 1024;
    float *d_a = nullptr, *d_b = nullptr, *d_c = nullptr;
    CHECK_HIP(hipMalloc(&d_a, n * sizeof(float)));
    CHECK_HIP(hipMalloc(&d_b, n * sizeof(float)));
    CHECK_HIP(hipMalloc(&d_c, n * sizeof(float)));

    for (int b = 0; b < std::min(totalCUs, 16); ++b) {
        auto mask = maskForBits({b}, totalCUs);
        hipStream_t stream = createStreamWithMask(mask, totalCUs);
        if (!stream) {
            printf("%d\tFAILED\n", b);
            continue;
        }
        double mean = measure(stream, d_a, d_b, d_c, n, 128, 256, 2, 10);
        printf("%d\t%.3f\n", b, mean);
        CHECK_HIP(hipStreamDestroy(stream));
    }

    // 3. Contiguous masks of varying size
    printf("\n=== Contiguous mask timing ===\n");
    printf("count\tbits_used\tmean_ms\n");
    std::vector<int> counts;
    for (int c = 1; c <= totalCUs; c *= 2) counts.push_back(c);
    if (counts.back() != totalCUs) counts.push_back(totalCUs);
    for (int c : counts) {
        if (c > totalCUs) continue;
        std::vector<int> bits;
        for (int i = 0; i < c; ++i) bits.push_back(i);
        auto mask = maskForBits(bits, totalCUs);
        hipStream_t stream = createStreamWithMask(mask, totalCUs);
        if (!stream) {
            printf("%d\tFAILED\n", c);
            continue;
        }
        double mean = measure(stream, d_a, d_b, d_c, n, 256, 256, 2, 10);
        printf("%d\t0..%d\t\t%.3f\n", c, c - 1, mean);
        CHECK_HIP(hipStreamDestroy(stream));
    }

    // 4. Non-contiguous masks with same bit count
    printf("\n=== Non-contiguous mask timing (4 bits) ===\n");
    printf("pattern\t\t\tmean_ms\n");
    std::vector<std::vector<int>> patterns = {
        {0, 1, 2, 3},
        {0, 5, 10, 15},
        {0, 4, 8, 12},
        {16, 17, 18, 19},
    };
    for (const auto& bits : patterns) {
        auto mask = maskForBits(bits, totalCUs);
        printMask("", mask);
        hipStream_t stream = createStreamWithMask(mask, totalCUs);
        if (!stream) continue;
        double mean = measure(stream, d_a, d_b, d_c, n, 128, 256, 2, 10);
        printf("  mean=%.3f ms\n\n", mean);
        CHECK_HIP(hipStreamDestroy(stream));
    }

    CHECK_HIP(hipFree(d_a));
    CHECK_HIP(hipFree(d_b));
    CHECK_HIP(hipFree(d_c));
    return 0;
}
