CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -Iinclude
BENCH_TLSF_FLAGS :=
BENCH_TLSF_SRC :=

ifneq ($(TLSF_DIR),)
BENCH_TLSF_FLAGS := -DHAVE_TLSF -I$(TLSF_DIR)
BENCH_TLSF_SRC := $(TLSF_DIR)/tlsf.c
endif

.PHONY: test bench clean FORCE

test: tests/test_memory_pool
	./tests/test_memory_pool

bench: bench/bench_memory_pool
	./bench/bench_memory_pool

tests/test_memory_pool: src/memory_pool.c tests/test_memory_pool.c include/memory_pool.h
	$(CC) $(CFLAGS) src/memory_pool.c tests/test_memory_pool.c -o $@

bench/bench_memory_pool: FORCE src/memory_pool.c bench/bench_memory_pool.c include/memory_pool.h
	$(CC) $(CFLAGS) $(BENCH_TLSF_FLAGS) -O2 src/memory_pool.c bench/bench_memory_pool.c $(BENCH_TLSF_SRC) -o $@

FORCE:

clean:
	$(RM) tests/test_memory_pool bench/bench_memory_pool
