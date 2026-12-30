#pragma once

// Counts of operator new and delete since boot (kept by src/new.cpp). Take the counts before
// and after a piece of code to see how many allocations it makes, and how many land in PSRAM.
// Direct malloc() / extmem_malloc() calls aren't counted.

#include <stdint.h>

struct AllocCounts {
	uint32_t news = 0;
	uint32_t news_in_psram = 0;
	uint32_t deletes = 0;
};

AllocCounts alloc_counts_now();

// What happened between two readings
inline AllocCounts alloc_counts_since(const AllocCounts &before) {
	const AllocCounts now = alloc_counts_now();
	AllocCounts difference;
	difference.news = now.news - before.news;
	difference.news_in_psram = now.news_in_psram - before.news_in_psram;
	difference.deletes = now.deletes - before.deletes;
	return difference;
}
