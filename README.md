# Memory Pool

Standalone fixed-block memory pool for C projects that avoid dynamic allocation at runtime.

The pool divides caller-provided storage into power-of-two block classes from 4 to 1024 bytes, with 32 blocks per class. Allocation uses bitmaps, so block lookup is deterministic and does not depend on `malloc`.

## Build

```sh
make test
```

## Benchmark

```sh
make bench
```

The benchmark compares this pool against the platform `malloc/free` with the same rotating live set and request-size pattern. Results are machine-dependent; use them to compare relative behavior on the target system, not as universal numbers.

An optional TLSF comparison can be enabled without vendoring TLSF into this repo:

```sh
make bench TLSF_DIR=/path/to/tlsf
```

The benchmark suite includes three embedded-style workloads:

- `churn`: mixed-size allocation/free with a small rotating live set.
- `burst-reset`: many allocations followed by an arena-style reset.
- `fragmentation`: mixed allocations, partial frees, and refill pressure.

It also includes two local baselines:

- `first-fit`: simple arena allocator with a linked free list.
- `bump`: reset-only allocator that is extremely fast but cannot free individual blocks.

## Example

```c
uint8_t storage[mpool_required_size()];
mpool_t pool;

mpool_init(&pool, storage, sizeof(storage));
void *packet = mpool_alloc(&pool, 128);
mpool_free(&pool, packet);
```

This repository is a cleaned standalone version of an internship-era embedded memory allocator experiment.
