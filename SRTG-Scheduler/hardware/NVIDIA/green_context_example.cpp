/*
 * Reference sketch: using CUDA Green Contexts to enforce SRTG GCU allocations.
 *
 * This file is a theoretical example based on the CUDA 13.1+ Green Context API.
 * It has NOT been compiled or run because we do not currently have access to an
 * NVIDIA GPU. It is intended to show the API shape that an NVIDIA dispatch bridge
 * would use.
 *
 * TODO when hardware is available:
 *   - Compile with nvcc and CUDA 13.1+.
 *   - Verify that kernels launched on a green-context stream only use the
 *     requested SMs.
 *   - Measure execution-time stability vs. requested GCU count.
 *   - Test alignment behavior on different compute capabilities.
 */

#include <cuda_runtime_api.h>
#include <cuda_runtime.h>
#include <stdio.h>
#include <stdlib.h>

#define CUDA_CHECK(cmd) do { \
    cudaError_t e = cmd; \
    if (e != cudaSuccess) { \
        fprintf(stderr, "CUDA error at %s:%d: %s\n", __FILE__, __LINE__, \
                cudaGetErrorString(e)); \
        exit(1); \
    } \
} while (0)

__global__ void vector_add(const float *a, const float *b, float *c, int n)
{
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    int stride = gridDim.x * blockDim.x;
    for (int i = idx; i < n; i += stride) {
        c[i] = a[i] + b[i];
    }
}

// Allocate a green context with exactly 'requestedGcu' SMs, rounded up to the
// device's alignment. Returns the actual number of SMs in the created context.
static int createGreenContextForGcu(int deviceId, int requestedGcu,
                                    cudaGreenCtx_t *outCtx,
                                    cudaStream_t *outStream)
{
    cudaDevResource allSMs {};
    CUDA_CHECK(cudaDeviceGetDevResource(deviceId, &allSMs, cudaDevResourceTypeSm));

    // The requested count must satisfy the device alignment. For CC 9.0+ the
    // default alignment is 8; for 7.x/8.x it is 2. Here we round up
    // conservatively. A real bridge should query smCoscheduledAlignment.
    int alignment = 8;
    int allocatedSMs = ((requestedGcu + alignment - 1) / alignment) * alignment;
    if (allocatedSMs > (int)allSMs.sm.smCount) {
        allocatedSMs = allSMs.sm.smCount;
    }

    cudaDevSmResourceGroupParams params {};
    params.smCount = (unsigned int)allocatedSMs;

    cudaDevResource jobRes {}, remainderRes {};
    CUDA_CHECK(cudaDevSmResourceSplit(&jobRes, 1, &allSMs, &remainderRes, 0, &params));

    cudaDevResourceDesc desc {};
    CUDA_CHECK(cudaDevResourceGenerateDesc(&desc, 1, &jobRes));

    CUDA_CHECK(cudaGreenCtxCreate(outCtx, desc, deviceId, 0));
    CUDA_CHECK(cudaGreenCtxStreamCreate(outStream, *outCtx, cudaStreamNonBlocking));

    return (int)jobRes.sm.smCount;
}

int main(int argc, char **argv)
{
    int deviceId = 0;
    int requestedGcu = (argc > 1) ? atoi(argv[1]) : 4;

    CUDA_CHECK(cudaSetDevice(deviceId));

    cudaDeviceProp prop;
    CUDA_CHECK(cudaGetDeviceProperties(&prop, deviceId));
    printf("Device: %s\n", prop.name);
    printf("Total SMs: %d\n", prop.multiProcessorCount);

    cudaGreenCtx_t greenCtx;
    cudaStream_t stream;
    int allocatedSMs = createGreenContextForGcu(deviceId, requestedGcu,
                                                &greenCtx, &stream);
    printf("Requested GCUs: %d, allocated SMs: %d\n", requestedGcu, allocatedSMs);

    const int n = 8 * 1024 * 1024;
    float *d_a = nullptr, *d_b = nullptr, *d_c = nullptr;
    CUDA_CHECK(cudaMalloc(&d_a, n * sizeof(float)));
    CUDA_CHECK(cudaMalloc(&d_b, n * sizeof(float)));
    CUDA_CHECK(cudaMalloc(&d_c, n * sizeof(float)));

    int blockSize = 256;
    int gridSize = (n + blockSize - 1) / blockSize;
    vector_add<<<gridSize, blockSize, 0, stream>>>(d_a, d_b, d_c, n);
    CUDA_CHECK(cudaStreamSynchronize(stream));

    CUDA_CHECK(cudaFree(d_a));
    CUDA_CHECK(cudaFree(d_b));
    CUDA_CHECK(cudaFree(d_c));
    CUDA_CHECK(cudaStreamDestroy(stream));
    CUDA_CHECK(cudaGreenCtxDestroy(greenCtx));

    return 0;
}
