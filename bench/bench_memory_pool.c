#define _POSIX_C_SOURCE 199309L

#include "memory_pool.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef HAVE_TLSF
#include "tlsf.h"
#endif

#define ARENA_SIZE 65408u
#define CHURN_ITERATIONS 200000u
#define CHURN_LIVE_SET 16u
#define BURST_ROUNDS 1000u
#define BURST_ALLOCS 128u
#define FRAG_ROUNDS 5000u
#define FRAG_LIVE_SET 96u

typedef struct {
    const char *name;
    uint64_t ns;
    size_t ops;
    size_t failures;
} bench_result_t;

typedef struct first_fit_block {
    size_t size;
    int free;
    struct first_fit_block *next;
} first_fit_block_t;

typedef struct {
    uint8_t *storage;
    size_t size;
    first_fit_block_t *head;
} first_fit_t;

typedef struct {
    uint8_t *storage;
    size_t size;
    size_t offset;
} bump_t;

static uint64_t monotonic_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static size_t align_up(size_t value)
{
    size_t alignment = sizeof(void *);
    return (value + alignment - 1u) & ~(alignment - 1u);
}

static size_t request_size(size_t i)
{
    static const size_t sizes[] = { 4, 8, 16, 24, 40, 64, 96, 128, 192, 256, 384, 512 };
    return sizes[i % (sizeof(sizes) / sizeof(sizes[0]))];
}

static void print_result(const char *workload, bench_result_t result)
{
    double ns_per_op = result.ops == 0u ? 0.0 : (double)result.ns / (double)result.ops;

    printf("%-18s %-12s %9zu ops %8.2f ns/op %5zu failures\n",
           workload, result.name, result.ops, ns_per_op, result.failures);
}

static void first_fit_init(first_fit_t *allocator, void *storage, size_t size)
{
    allocator->storage = storage;
    allocator->size = size;
    allocator->head = (first_fit_block_t *)storage;
    allocator->head->size = size - sizeof(first_fit_block_t);
    allocator->head->free = 1;
    allocator->head->next = NULL;
}

static void *first_fit_alloc(first_fit_t *allocator, size_t size)
{
    size = align_up(size);

    for (first_fit_block_t *block = allocator->head; block != NULL; block = block->next) {
        if (!block->free || block->size < size) {
            continue;
        }

        if (block->size >= size + sizeof(first_fit_block_t) + sizeof(void *)) {
            first_fit_block_t *next = (first_fit_block_t *)((uint8_t *)(block + 1) + size);
            next->size = block->size - size - sizeof(first_fit_block_t);
            next->free = 1;
            next->next = block->next;
            block->next = next;
            block->size = size;
        }

        block->free = 0;
        return block + 1;
    }

    return NULL;
}

static void first_fit_free(first_fit_t *allocator, void *ptr)
{
    (void)allocator;
    if (ptr == NULL) {
        return;
    }

    first_fit_block_t *block = ((first_fit_block_t *)ptr) - 1;
    block->free = 1;

    for (first_fit_block_t *cursor = block; cursor != NULL && cursor->next != NULL;) {
        if (cursor->free && cursor->next->free) {
            cursor->size += sizeof(first_fit_block_t) + cursor->next->size;
            cursor->next = cursor->next->next;
        } else {
            cursor = cursor->next;
        }
    }
}

static void bump_init(bump_t *allocator, void *storage, size_t size)
{
    allocator->storage = storage;
    allocator->size = size;
    allocator->offset = 0;
}

static void bump_reset(bump_t *allocator)
{
    allocator->offset = 0;
}

static void *bump_alloc(bump_t *allocator, size_t size)
{
    size = align_up(size);
    if (allocator->offset + size > allocator->size) {
        return NULL;
    }

    void *ptr = allocator->storage + allocator->offset;
    allocator->offset += size;
    return ptr;
}

static bench_result_t churn_mpool(void)
{
    uint8_t storage[ARENA_SIZE];
    mpool_t pool;
    void *items[CHURN_LIVE_SET] = { 0 };
    bench_result_t result = { "mpool", 0, CHURN_ITERATIONS * 2u, 0 };

    mpool_init(&pool, storage, sizeof(storage));
    uint64_t start = monotonic_ns();
    for (size_t i = 0; i < CHURN_ITERATIONS; i++) {
        size_t slot = i % CHURN_LIVE_SET;
        if (items[slot] != NULL) {
            mpool_free(&pool, items[slot]);
        }
        items[slot] = mpool_alloc(&pool, request_size(i));
        result.failures += items[slot] == NULL;
    }
    for (size_t i = 0; i < CHURN_LIVE_SET; i++) {
        mpool_free(&pool, items[i]);
    }
    result.ns = monotonic_ns() - start;
    return result;
}

static bench_result_t churn_first_fit(void)
{
    uint8_t storage[ARENA_SIZE];
    first_fit_t allocator;
    void *items[CHURN_LIVE_SET] = { 0 };
    bench_result_t result = { "first-fit", 0, CHURN_ITERATIONS * 2u, 0 };

    first_fit_init(&allocator, storage, sizeof(storage));
    uint64_t start = monotonic_ns();
    for (size_t i = 0; i < CHURN_ITERATIONS; i++) {
        size_t slot = i % CHURN_LIVE_SET;
        first_fit_free(&allocator, items[slot]);
        items[slot] = first_fit_alloc(&allocator, request_size(i));
        result.failures += items[slot] == NULL;
    }
    for (size_t i = 0; i < CHURN_LIVE_SET; i++) {
        first_fit_free(&allocator, items[i]);
    }
    result.ns = monotonic_ns() - start;
    return result;
}

static bench_result_t churn_malloc(void)
{
    void *items[CHURN_LIVE_SET] = { 0 };
    bench_result_t result = { "malloc", 0, CHURN_ITERATIONS * 2u, 0 };

    uint64_t start = monotonic_ns();
    for (size_t i = 0; i < CHURN_ITERATIONS; i++) {
        size_t slot = i % CHURN_LIVE_SET;
        free(items[slot]);
        items[slot] = malloc(request_size(i));
        result.failures += items[slot] == NULL;
    }
    for (size_t i = 0; i < CHURN_LIVE_SET; i++) {
        free(items[i]);
    }
    result.ns = monotonic_ns() - start;
    return result;
}

#ifdef HAVE_TLSF
static bench_result_t churn_tlsf(void)
{
    union {
        long double align;
        uint8_t bytes[ARENA_SIZE];
    } storage;
    tlsf_t tlsf = tlsf_create_with_pool(storage.bytes, sizeof(storage.bytes));
    void *items[CHURN_LIVE_SET] = { 0 };
    bench_result_t result = { "tlsf", 0, CHURN_ITERATIONS * 2u, 0 };

    uint64_t start = monotonic_ns();
    for (size_t i = 0; i < CHURN_ITERATIONS; i++) {
        size_t slot = i % CHURN_LIVE_SET;
        tlsf_free(tlsf, items[slot]);
        items[slot] = tlsf_malloc(tlsf, request_size(i));
        result.failures += items[slot] == NULL;
    }
    for (size_t i = 0; i < CHURN_LIVE_SET; i++) {
        tlsf_free(tlsf, items[i]);
    }
    result.ns = monotonic_ns() - start;
    return result;
}
#endif

static bench_result_t burst_mpool(void)
{
    uint8_t storage[ARENA_SIZE];
    mpool_t pool;
    bench_result_t result = { "mpool", 0, BURST_ROUNDS * BURST_ALLOCS, 0 };

    mpool_init(&pool, storage, sizeof(storage));
    uint64_t start = monotonic_ns();
    for (size_t round = 0; round < BURST_ROUNDS; round++) {
        mpool_reset(&pool);
        for (size_t i = 0; i < BURST_ALLOCS; i++) {
            result.failures += mpool_alloc(&pool, request_size(i)) == NULL;
        }
    }
    result.ns = monotonic_ns() - start;
    return result;
}

static bench_result_t burst_bump(void)
{
    uint8_t storage[ARENA_SIZE];
    bump_t allocator;
    bench_result_t result = { "bump", 0, BURST_ROUNDS * BURST_ALLOCS, 0 };

    bump_init(&allocator, storage, sizeof(storage));
    uint64_t start = monotonic_ns();
    for (size_t round = 0; round < BURST_ROUNDS; round++) {
        bump_reset(&allocator);
        for (size_t i = 0; i < BURST_ALLOCS; i++) {
            result.failures += bump_alloc(&allocator, request_size(i)) == NULL;
        }
    }
    result.ns = monotonic_ns() - start;
    return result;
}

static bench_result_t burst_first_fit(void)
{
    uint8_t storage[ARENA_SIZE];
    first_fit_t allocator;
    bench_result_t result = { "first-fit", 0, BURST_ROUNDS * BURST_ALLOCS, 0 };

    uint64_t start = monotonic_ns();
    for (size_t round = 0; round < BURST_ROUNDS; round++) {
        first_fit_init(&allocator, storage, sizeof(storage));
        for (size_t i = 0; i < BURST_ALLOCS; i++) {
            result.failures += first_fit_alloc(&allocator, request_size(i)) == NULL;
        }
    }
    result.ns = monotonic_ns() - start;
    return result;
}

static bench_result_t burst_malloc(void)
{
    void *items[BURST_ALLOCS];
    bench_result_t result = { "malloc", 0, BURST_ROUNDS * BURST_ALLOCS * 2u, 0 };

    uint64_t start = monotonic_ns();
    for (size_t round = 0; round < BURST_ROUNDS; round++) {
        for (size_t i = 0; i < BURST_ALLOCS; i++) {
            items[i] = malloc(request_size(i));
            result.failures += items[i] == NULL;
        }
        for (size_t i = 0; i < BURST_ALLOCS; i++) {
            free(items[i]);
        }
    }
    result.ns = monotonic_ns() - start;
    return result;
}

static bench_result_t frag_mpool(void)
{
    uint8_t storage[ARENA_SIZE];
    mpool_t pool;
    void *items[FRAG_LIVE_SET];
    bench_result_t result = { "mpool", 0, FRAG_ROUNDS * FRAG_LIVE_SET * 2u, 0 };

    mpool_init(&pool, storage, sizeof(storage));
    uint64_t start = monotonic_ns();
    for (size_t round = 0; round < FRAG_ROUNDS; round++) {
        memset(items, 0, sizeof(items));
        for (size_t i = 0; i < FRAG_LIVE_SET; i++) {
            items[i] = mpool_alloc(&pool, request_size(i + round));
            result.failures += items[i] == NULL;
        }
        for (size_t i = 0; i < FRAG_LIVE_SET; i += 2u) {
            mpool_free(&pool, items[i]);
            items[i] = NULL;
        }
        for (size_t i = 0; i < FRAG_LIVE_SET; i += 2u) {
            items[i] = mpool_alloc(&pool, 96);
            result.failures += items[i] == NULL;
        }
        for (size_t i = 0; i < FRAG_LIVE_SET; i++) {
            mpool_free(&pool, items[i]);
        }
    }
    result.ns = monotonic_ns() - start;
    return result;
}

static bench_result_t frag_first_fit(void)
{
    uint8_t storage[ARENA_SIZE];
    first_fit_t allocator;
    void *items[FRAG_LIVE_SET];
    bench_result_t result = { "first-fit", 0, FRAG_ROUNDS * FRAG_LIVE_SET * 2u, 0 };

    first_fit_init(&allocator, storage, sizeof(storage));
    uint64_t start = monotonic_ns();
    for (size_t round = 0; round < FRAG_ROUNDS; round++) {
        memset(items, 0, sizeof(items));
        for (size_t i = 0; i < FRAG_LIVE_SET; i++) {
            items[i] = first_fit_alloc(&allocator, request_size(i + round));
            result.failures += items[i] == NULL;
        }
        for (size_t i = 0; i < FRAG_LIVE_SET; i += 2u) {
            first_fit_free(&allocator, items[i]);
            items[i] = NULL;
        }
        for (size_t i = 0; i < FRAG_LIVE_SET; i += 2u) {
            items[i] = first_fit_alloc(&allocator, 96);
            result.failures += items[i] == NULL;
        }
        for (size_t i = 0; i < FRAG_LIVE_SET; i++) {
            first_fit_free(&allocator, items[i]);
        }
    }
    result.ns = monotonic_ns() - start;
    return result;
}

static bench_result_t frag_malloc(void)
{
    void *items[FRAG_LIVE_SET];
    bench_result_t result = { "malloc", 0, FRAG_ROUNDS * FRAG_LIVE_SET * 2u, 0 };

    uint64_t start = monotonic_ns();
    for (size_t round = 0; round < FRAG_ROUNDS; round++) {
        memset(items, 0, sizeof(items));
        for (size_t i = 0; i < FRAG_LIVE_SET; i++) {
            items[i] = malloc(request_size(i + round));
            result.failures += items[i] == NULL;
        }
        for (size_t i = 0; i < FRAG_LIVE_SET; i += 2u) {
            free(items[i]);
            items[i] = NULL;
        }
        for (size_t i = 0; i < FRAG_LIVE_SET; i += 2u) {
            items[i] = malloc(96);
            result.failures += items[i] == NULL;
        }
        for (size_t i = 0; i < FRAG_LIVE_SET; i++) {
            free(items[i]);
        }
    }
    result.ns = monotonic_ns() - start;
    return result;
}

#ifdef HAVE_TLSF
static bench_result_t frag_tlsf(void)
{
    union {
        long double align;
        uint8_t bytes[ARENA_SIZE];
    } storage;
    tlsf_t tlsf = tlsf_create_with_pool(storage.bytes, sizeof(storage.bytes));
    void *items[FRAG_LIVE_SET];
    bench_result_t result = { "tlsf", 0, FRAG_ROUNDS * FRAG_LIVE_SET * 2u, 0 };

    uint64_t start = monotonic_ns();
    for (size_t round = 0; round < FRAG_ROUNDS; round++) {
        memset(items, 0, sizeof(items));
        for (size_t i = 0; i < FRAG_LIVE_SET; i++) {
            items[i] = tlsf_malloc(tlsf, request_size(i + round));
            result.failures += items[i] == NULL;
        }
        for (size_t i = 0; i < FRAG_LIVE_SET; i += 2u) {
            tlsf_free(tlsf, items[i]);
            items[i] = NULL;
        }
        for (size_t i = 0; i < FRAG_LIVE_SET; i += 2u) {
            items[i] = tlsf_malloc(tlsf, 96);
            result.failures += items[i] == NULL;
        }
        for (size_t i = 0; i < FRAG_LIVE_SET; i++) {
            tlsf_free(tlsf, items[i]);
        }
    }
    result.ns = monotonic_ns() - start;
    return result;
}
#endif

int main(void)
{
    printf("%-18s %-12s %9s %13s %13s\n", "workload", "allocator", "ops", "time", "failures");
    printf("----------------------------------------------------------------\n");

    print_result("churn", churn_mpool());
    print_result("churn", churn_first_fit());
    print_result("churn", churn_malloc());
#ifdef HAVE_TLSF
    print_result("churn", churn_tlsf());
#endif

    print_result("burst-reset", burst_mpool());
    print_result("burst-reset", burst_bump());
    print_result("burst-reset", burst_first_fit());
    print_result("burst-reset", burst_malloc());

    print_result("fragmentation", frag_mpool());
    print_result("fragmentation", frag_first_fit());
    print_result("fragmentation", frag_malloc());
#ifdef HAVE_TLSF
    print_result("fragmentation", frag_tlsf());
#else
    printf("\nTLSF skipped; run with TLSF_DIR=/path/to/tlsf for optional comparison.\n");
#endif

    return 0;
}
