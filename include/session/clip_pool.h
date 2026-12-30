#pragma once

// A fixed pool of memory for Session clips. The memory is reserved once (in PSRAM on the Teensy,
// at link time), and storing, loading and launching clips take pieces of it instead of asking the
// heap. Which pieces are in use is kept in a small table, sorted by where each starts; a new piece
// goes in the first gap that fits it, so freed space is reused.
//
// Plain C++ with no Arduino, so it's tested on the host: test/native/clip_pool_test.cpp.

#include <stddef.h>
#include <stdint.h>

template<uint16_t max_pieces>
class ClipPool {
public:
	ClipPool(unsigned char* memory, size_t size)
		: memory(memory), capacity(static_cast<uint32_t>(size)) {}

	// A piece of at least `size` bytes, 8-byte aligned, or nullptr if there's no gap big enough or
	// the table is full.
	void* allocate(size_t size) {
		if (
			size == 0
			|| size > capacity
			|| piece_count >= max_pieces
		)
			return nullptr;
		const uint32_t wanted = rounded(static_cast<uint32_t>(size));
		uint32_t start = 0;
		uint16_t index = 0;
		for (; index < piece_count; ++index) {
			if (pieces[index].start - start >= wanted)
				break;
			start = pieces[index].start + pieces[index].size;
		}
		if (
			index == piece_count
			&& capacity - start < wanted
		)
			return nullptr;
		for (uint16_t move = piece_count; move > index; --move)
			pieces[move] = pieces[move - 1];
		pieces[index] = Piece{start, wanted};
		++piece_count;
		used += wanted;
		return memory + start;
	}

	// Gives a piece back. False if it isn't one of this pool's pieces (nullptr is fine: true).
	bool release(void* pointer) {
		if (pointer == nullptr)
			return true;
		if (!owns(pointer))
			return false;
		const uint32_t start = static_cast<uint32_t>(static_cast<unsigned char*>(pointer) - memory);
		for (uint16_t index = 0; index < piece_count; ++index) {
			if (pieces[index].start != start)
				continue;
			used -= pieces[index].size;
			for (uint16_t move = index; move + 1 < piece_count; ++move)
				pieces[move] = pieces[move + 1];
			--piece_count;
			return true;
		}
		return false;
	}

	bool owns(const void* pointer) const {
		const unsigned char* byte = static_cast<const unsigned char*>(pointer);
		return byte >= memory
			&& byte < memory + capacity;
	}

	size_t size() const { return capacity; }
	size_t bytes_used() const { return used; }
	uint16_t pieces_used() const { return piece_count; }

	// The biggest piece that could be allocated now.
	size_t largest_free() const {
		uint32_t largest = 0;
		uint32_t start = 0;
		for (uint16_t index = 0; index < piece_count; ++index) {
			const uint32_t gap = pieces[index].start - start;
			if (gap > largest)
				largest = gap;
			start = pieces[index].start + pieces[index].size;
		}
		if (capacity - start > largest)
			largest = capacity - start;
		return largest & ~static_cast<uint32_t>(7u);
	}

private:
	struct Piece {
		uint32_t start;
		uint32_t size;
	};

	unsigned char* memory;
	uint32_t capacity;
	uint32_t used = 0;
	uint16_t piece_count = 0;
	Piece pieces[max_pieces] = {};

	static uint32_t rounded(uint32_t size) {
		return (size + 7u) & ~static_cast<uint32_t>(7u);
	}
};
