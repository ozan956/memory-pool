#define _POSIX_C_SOURCE 199309L

#include "memory_pool.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#ifdef HAVE_TLSF
#include "tlsf.h"
#endif

#define ITERATIONS 200000u
#define LIVE_SET 16u

static uint64_t monotonic_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static size_t request_size(size_t i)
{
    static const size_t sizes[] = { 4, 8, 16, 24, 40, 64, 96, 128, 192, 256, 384, 512 };
    return sizes[i % (sizeof(sizes) / sizeof(sizes[0]))];
}

static void bench_mpool(void)
{
    uint8_t storage[65408];
    mpool_t pool;
    void *items[LIVE_SET] = { 0 };
    uint64_t start;
    uint64_t end;

    if (mpool_init(&pool, storage, sizeof(storage)) != 0) {
        printf("mpool init failed\n");
        return;
    }

    start = monotonic_ns();
    for (size_t i = 0; i < ITERATIONS; i++) {
        size_t slot = i % LIVE_SET;
        if (items[slot] != NULL) {
            mpool_free(&pool, items[slot]);
        }
        items[slot] = mpool_alloc(&pool, request_size(i));
        if (items[slot] == NULL) {
            printf("mpool alloc failed at iteration %zu\n", i);
            return;
        }
    }
    for (size_t i = 0; i < LIVE_SET; i++) {
        if (items[i] != NULL) {
            mpool_free(&pool, items[i]);
        }
    }
    end = monotonic_ns();

    printf("mpool:       %u alloc/free cycles, %.2f ns/op\n",
           ITERATIONS, (double)(end - start) / (double)(ITERATIONS * 2u));
}

static void bench_malloc(void)
{
    void *items[LIVE_SET] = { 0 };
    uint64_t start = monotonic_ns();

    for (size_t i = 0; i < ITERATIONS; i++) {
        size_t slot = i % LIVE_SET;
        free(items[slot]);
        items[slot] = malloc(request_size(i));
        if (items[slot] == NULL) {
            printf("malloc failed at iteration %zu\n", i);
            return;
        }
    }
    for (size_t i = 0; i < LIVE_SET; i++) {
        free(items[i]);
    }

    uint64_t end = monotonic_ns();
    printf("malloc/free: %u alloc/free cycles, %.2f ns/op\n",
           ITERATIONS, (double)(end - start) / (double)(ITERATIONS * 2u));
}

#ifdef HAVE_TLSF
static void bench_tlsf(void)
{
    union {
        long double align;
        uint8_t bytes[65408];
    } storage;
    tlsf_t tlsf = tlsf_create_with_pool(storage.bytes, sizeof(storage.bytes));
    void *items[LIVE_SET] = { 0 };
    uint64_t start;
    uint64_t end;

    if (tlsf == NULL) {
        printf("tlsf init failed\n");
        return;
    }

    start = monotonic_ns();
    for (size_t i = 0; i < ITERATIONS; i++) {
        size_t slot = i % LIVE_SET;
        if (items[slot] != NULL) {
            tlsf_free(tlsf, items[slot]);
        }
        items[slot] = tlsf_malloc(tlsf, request_size(i));
        if (items[slot] == NULL) {
            printf("tlsf alloc failed at iteration %zu\n", i);
            return;
        }
    }
    for (size_t i = 0; i < LIVE_SET; i++) {
        if (items[i] != NULL) {
            tlsf_free(tlsf, items[i]);
        }
    }
    end = monotonic_ns();

    printf("tlsf:        %u alloc/free cycles, %.2f ns/op\n",
           ITERATIONS, (double)(end - start) / (double)(ITERATIONS * 2u));
}
#endif

int main(void)
{
    bench_mpool();
    bench_malloc();
#ifdef HAVE_TLSF
    bench_tlsf();
#else
    printf("tlsf:        skipped; run with TLSF_DIR=/path/to/tlsf\n");
#endif
    return 0;
}
