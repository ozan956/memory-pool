#include "memory_pool.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

int main(void)
{
    uint8_t storage[65408];
    mpool_t pool;

    assert(mpool_required_size() == sizeof(storage));
    assert(mpool_init(&pool, storage, sizeof(storage)) == 0);

    int *small = (int *)mpool_alloc(&pool, sizeof(int));
    uint8_t *large = (uint8_t *)mpool_alloc(&pool, 900);

    assert(small != NULL);
    assert(large != NULL);
    *small = 42;
    memset(large, 0xAB, 900);

    assert(mpool_free(&pool, small) == 0);
    assert(mpool_free(&pool, large) == 0);
    assert(mpool_free(&pool, large) == -1);
    assert(mpool_alloc(&pool, 2048) == NULL);

    return 0;
}
