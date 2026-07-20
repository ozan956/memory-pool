#ifndef MEMORY_POOL_H
#define MEMORY_POOL_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MPOOL_CLASS_COUNT 9u
#define MPOOL_BLOCKS_PER_CLASS 32u
#define MPOOL_MIN_BLOCK_SIZE 4u

typedef struct {
    uint8_t *storage;
    size_t storage_size;
    size_t class_offsets[MPOOL_CLASS_COUNT];
    uint32_t used[MPOOL_CLASS_COUNT];
} mpool_t;

size_t mpool_required_size(void);
int mpool_init(mpool_t *pool, void *storage, size_t storage_size);
void *mpool_alloc(mpool_t *pool, size_t size);
int mpool_free(mpool_t *pool, void *ptr);
void mpool_reset(mpool_t *pool);
size_t mpool_block_size(size_t class_index);

#ifdef __cplusplus
}
#endif

#endif
