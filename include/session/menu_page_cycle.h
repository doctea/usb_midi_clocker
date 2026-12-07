#pragma once

// What the Session button does to the menu, worked out without the menu itself so it can be tested.
// Pages are menu page indexes.
//
// - Not on any of the selected lane's pages: remember where the menu is, and go to the first one.
//   (Still on a page the cycle opened, e.g. after changing bank: keep the place it started from.)
// - On one of them: go to the next. After the last, go back to where the menu was.
// - Back: go to where the menu was, straight away.

#include <stdint.h>

class MenuPageCycle {
public:
	static constexpr int none = -1;

	// The page the cycle started from; none when there isn't one.
	int return_page() const { return start_page; }

	// The page to open next, or none. `pages` are the selected lane's pages for its current knob page,
	// in order and without repeats; `current` is the page showing now.
	int next(const int* pages, uint8_t count, int current) {
		if (
			pages == nullptr
			|| count == 0
		)
			return none;

		for (uint8_t index = 0; index < count; ++index) {
			if (pages[index] != current)
				continue;
			if (index + 1 < count)
				return this->opened(pages[index + 1]);
			// the last one: back to where the menu was, or round again when there's nowhere to go back to
			const int return_to = this->back(current);
			if (return_to != none)
				return return_to;
			if (count > 1)
				return this->opened(pages[0]);
			return none;
		}

		if (
			this->start_page == none
			|| current != this->cycle_page
		)
			this->start_page = current;
		return this->opened(pages[0]);
	}

	// Where the menu was before the cycle started, or none; either way the cycle is over.
	int back(int current) {
		const int return_to = this->start_page;
		this->start_page = none;
		this->cycle_page = none;
		if (return_to == current)
			return none;
		return return_to;
	}

private:
	int start_page = none;
	int cycle_page = none;		// the last page the cycle opened

	int opened(int page) {
		this->cycle_page = page;
		return page;
	}
};
