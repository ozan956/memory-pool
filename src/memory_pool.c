#include "memory_pool.h"

#include <string.h>

#define MPOOL_FULL_MASK UINT32_MAX

static size_t class_for_size(size_t size)
{
    size_t block_size = MPOOL_MIN_BLOCK_SIZE;

    if (size == 0) {
        return MPOOL_CLASS_COUNT;
    }

    for (size_t class_index = 0; class_index < MPOOL_CLASS_COUNT; class_index++) {
        if (size <= block_size) {
            return class_index;
        }
        block_size <<= 1u;
    }

    return MPOOL_CLASS_COUNT;
}

static size_t class_offset(size_t class_index)
{
    size_t offset = 0;

    for (size_t i = 0; i < class_index; i++) {
        offset += MPOOL_BLOCKS_PER_CLASS * mpool_block_size(i);
    }

    return offset;
}

size_t mpool_block_size(size_t class_index)
{
    if (class_index >= MPOOL_CLASS_COUNT) {
        return 0;
    }

    return MPOOL_MIN_BLOCK_SIZE << class_index;
}

size_t mpool_required_size(void)
{
    return class_offset(MPOOL_CLASS_COUNT);
}

int mpool_init(mpool_t *pool, void *storage, size_t storage_size)
{
    if (pool == NULL || storage == NULL || storage_size < mpool_required_size()) {
        return -1;
    }

    pool->storage = (uint8_t *)storage;
    pool->storage_size = storage_size;
    memset(pool->used, 0, sizeof(pool->used));

    for (size_t class_index = 0; class_index < MPOOL_CLASS_COUNT; class_index++) {
        pool->class_offsets[class_index] = class_offset(class_index);
    }

    return 0;
}

void *mpool_alloc(mpool_t *pool, size_t size)
{
    if (pool == NULL || pool->storage == NULL) {
        return NULL;
    }

    size_t class_index = class_for_size(size);
    if (class_index >= MPOOL_CLASS_COUNT) {
        return NULL;
    }

    for (size_t candidate = class_index; candidate < MPOOL_CLASS_COUNT; candidate++) {
        if (pool->used[candidate] == MPOOL_FULL_MASK) {
            continue;
        }

        for (size_t block = 0; block < MPOOL_BLOCKS_PER_CLASS; block++) {
            uint32_t mask = 1u << block;
            if ((pool->used[candidate] & mask) == 0u) {
                pool->used[candidate] |= mask;
                size_t offset = pool->class_offsets[candidate] + block * mpool_block_size(candidate);
                return pool->storage + offset;
            }
        }
    }

    return NULL;
}

int mpool_free(mpool_t *pool, void *ptr)
{
    if (pool == NULL || pool->storage == NULL || ptr == NULL) {
        return -1;
    }

    uint8_t *byte_ptr = (uint8_t *)ptr;
    if (byte_ptr < pool->storage || byte_ptr >= pool->storage + pool->storage_size) {
        return -1;
    }

    size_t offset = (size_t)(byte_ptr - pool->storage);

    for (size_t class_index = 0; class_index < MPOOL_CLASS_COUNT; class_index++) {
        size_t class_start = pool->class_offsets[class_index];
        size_t class_size = MPOOL_BLOCKS_PER_CLASS * mpool_block_size(class_index);
        size_t class_end = class_start + class_size;

        if (offset >= class_start && offset < class_end) {
            size_t relative = offset - class_start;
            size_t block_size = mpool_block_size(class_index);

            if ((relative % block_size) != 0u) {
                return -1;
            }

            size_t block = relative / block_size;
            uint32_t mask = 1u << block;
            if ((pool->used[class_index] & mask) == 0u) {
                return -1;
            }

            pool->used[class_index] &= ~mask;
            memset(byte_ptr, 0, block_size);
            return 0;
        }
    }

    return -1;
}

void mpool_reset(mpool_t *pool)
{
    if (pool == NULL) {
        return;
    }

    memset(pool->used, 0, sizeof(pool->used));
}
