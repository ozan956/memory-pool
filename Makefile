CC ?= cc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -Iinclude

.PHONY: test clean

test: tests/test_memory_pool
	./tests/test_memory_pool

tests/test_memory_pool: src/memory_pool.c tests/test_memory_pool.c include/memory_pool.h
	$(CC) $(CFLAGS) src/memory_pool.c tests/test_memory_pool.c -o $@

clean:
	$(RM) tests/test_memory_pool
