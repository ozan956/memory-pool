# Embedded Memory Pool

Standalone fixed-block memory pool for C projects that avoid dynamic allocation at runtime.

The pool divides caller-provided storage into power-of-two block classes from 4 to 1024 bytes, with 32 blocks per class. Allocation uses bitmaps, so block lookup is deterministic and does not depend on `malloc`.

## Build

```sh
make test
```

## Example

```c
uint8_t storage[32704];
mpool_t pool;

mpool_init(&pool, storage, sizeof(storage));
void *packet = mpool_alloc(&pool, 128);
mpool_free(&pool, packet);
```

This repository is a cleaned standalone version of an internship-era embedded memory allocator experiment.
