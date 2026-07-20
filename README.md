# Memory Pool

Standalone fixed-block memory pool for C projects that avoid dynamic allocation at runtime.

The pool divides caller-provided storage into power-of-two block classes from 4 to 1024 bytes, with 32 blocks per class. Allocation uses bitmaps, so block lookup is deterministic and does not depend on `malloc`.

## Origin

This project is based on embedded C utility work from my 2023 internship. While reviewing the old internship backup, I extracted the allocator idea from board-specific code, rebuilt it as a standalone library, and added tests plus benchmark comparisons against a few allocator styles.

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

Latest local benchmark snapshot from the cleanup pass:

```text
workload           allocator          ops          time      failures
----------------------------------------------------------------
churn              mpool           400000 ops    13.60 ns/op     0 failures
churn              first-fit       400000 ops    11.88 ns/op     0 failures
churn              malloc          400000 ops     8.38 ns/op     0 failures
burst-reset        mpool           128000 ops     9.49 ns/op     0 failures
burst-reset        bump            128000 ops     1.53 ns/op     0 failures
burst-reset        first-fit       128000 ops    70.55 ns/op     0 failures
burst-reset        malloc          256000 ops    13.01 ns/op     0 failures
fragmentation      mpool           960000 ops    26.50 ns/op     0 failures
fragmentation      first-fit       960000 ops   181.12 ns/op     0 failures
fragmentation      malloc          960000 ops    18.74 ns/op     0 failures
```

These numbers are from one Linux laptop run. They are included to show the benchmark shape and relative behavior on this machine, not as a universal performance claim.

## Example

```c
uint8_t storage[mpool_required_size()];
mpool_t pool;

mpool_init(&pool, storage, sizeof(storage));
void *packet = mpool_alloc(&pool, 128);
mpool_free(&pool, packet);
```

This repository is a cleaned standalone version of the original internship-era memory allocator experiment.
