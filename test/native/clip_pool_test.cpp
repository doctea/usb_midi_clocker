// Host test for include/session/clip_pool.h:
//   g++ -std=c++11 -Wall -Wextra -I include test/native/clip_pool_test.cpp -o clip_pool_test && ./clip_pool_test

#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include "session/clip_pool.h"

static int failures = 0;
#define CHECK(condition) do { if (!(condition)) { std::printf("FAILED line %d: %s\n", __LINE__, #condition); ++failures; } } while (0)

alignas(8) static unsigned char memory[256];

static size_t offset(const void* pointer) {
	return static_cast<size_t>(static_cast<const unsigned char*>(pointer) - memory);
}

static void test_allocates_in_order_aligned() {
	ClipPool<8> pool(memory, sizeof(memory));
	void* a = pool.allocate(10);		// rounded to 16
	void* b = pool.allocate(8);
	void* c = pool.allocate(1);
	CHECK(a != nullptr && offset(a) == 0);
	CHECK(b != nullptr && offset(b) == 16);
	CHECK(c != nullptr && offset(c) == 24);
	CHECK(pool.bytes_used() == 32);
	CHECK(pool.pieces_used() == 3);
	CHECK(pool.allocate(0) == nullptr);
}

static void test_reuses_the_first_gap_that_fits() {
	ClipPool<8> pool(memory, sizeof(memory));
	void* a = pool.allocate(32);
	void* b = pool.allocate(16);
	void* c = pool.allocate(32);
	(void)a;
	(void)c;
	CHECK(pool.release(b));
	void* too_big = pool.allocate(24);		// doesn't fit in b's 16: after c
	CHECK(too_big != nullptr && offset(too_big) == 80);
	void* fits = pool.allocate(16);			// b's gap
	CHECK(fits != nullptr && offset(fits) == 32);
	CHECK(pool.bytes_used() == 32 + 16 + 32 + 24);
}

static void test_full_pool_and_full_table() {
	ClipPool<8> pool(memory, sizeof(memory));
	CHECK(pool.allocate(257) == nullptr);
	void* all = pool.allocate(256);
	CHECK(all != nullptr);
	CHECK(pool.allocate(8) == nullptr);
	CHECK(pool.largest_free() == 0);
	CHECK(pool.release(all));
	CHECK(pool.largest_free() == 256);

	ClipPool<2> small_table(memory, sizeof(memory));
	CHECK(small_table.allocate(8) != nullptr);
	CHECK(small_table.allocate(8) != nullptr);
	CHECK(small_table.allocate(8) == nullptr);	// no room in the table, though there's memory
}

static void test_release_checks_the_pointer() {
	ClipPool<8> pool(memory, sizeof(memory));
	void* a = pool.allocate(16);
	int elsewhere = 0;
	CHECK(pool.release(nullptr));
	CHECK(!pool.release(&elsewhere));
	CHECK(!pool.release(static_cast<unsigned char*>(a) + 8));	// not the start of a piece
	CHECK(pool.release(a));
	CHECK(!pool.release(a));									// twice
	CHECK(pool.bytes_used() == 0);
	CHECK(pool.pieces_used() == 0);
}

static void test_largest_free_sees_gaps_and_the_end() {
	ClipPool<8> pool(memory, sizeof(memory));
	void* a = pool.allocate(64);
	void* b = pool.allocate(64);
	void* c = pool.allocate(120);
	(void)c;
	CHECK(pool.largest_free() == 8);		// the end: 256 - 248
	CHECK(pool.release(a));
	CHECK(pool.largest_free() == 64);
	CHECK(pool.release(b));
	CHECK(pool.largest_free() == 128);		// a and b's gaps are next to each other
	void* joined = pool.allocate(128);
	CHECK(joined != nullptr && offset(joined) == 0);
}

int main() {
	test_allocates_in_order_aligned();
	test_reuses_the_first_gap_that_fits();
	test_full_pool_and_full_table();
	test_release_checks_the_pointer();
	test_largest_free_sees_gaps_and_the_end();
	if (failures > 0) {
		std::printf("%d clip pool checks failed\n", failures);
		return 1;
	}
	std::printf("clip pool tests passed\n");
	return 0;
}
