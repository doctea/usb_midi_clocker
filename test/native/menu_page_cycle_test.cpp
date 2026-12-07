// Host test for include/session/menu_page_cycle.h (no firmware needed):
//   g++ -std=c++11 -Wall -Wextra -I include test/native/menu_page_cycle_test.cpp -o menu_page_cycle_test && ./menu_page_cycle_test

#include <cassert>
#include <cstdio>
#include "session/menu_page_cycle.h"

static const int none = MenuPageCycle::none;

// Session presses from elsewhere: first page, second page, then back to where the menu was
static void cycles_then_returns() {
	MenuPageCycle cycle;
	const int pages[] = {20, 24};
	int current = 3;
	current = cycle.next(pages, 2, current);
	assert(current == 20);
	assert(cycle.return_page() == 3);
	current = cycle.next(pages, 2, current);
	assert(current == 24);
	current = cycle.next(pages, 2, current);
	assert(current == 3);
	assert(cycle.return_page() == none);
	// and it starts again
	assert(cycle.next(pages, 2, current) == 20);
}

// one page: press goes there, press again goes back
static void single_page_toggles() {
	MenuPageCycle cycle;
	const int pages[] = {20};
	assert(cycle.next(pages, 1, 3) == 20);
	assert(cycle.next(pages, 1, 20) == 3);
	// already there with nowhere to go back to: nothing to do
	assert(cycle.next(pages, 1, 20) == none);
}

// arriving on one of the pages some other way: carry on from it; after the last, round again
static void already_on_a_page_without_a_start() {
	MenuPageCycle cycle;
	const int pages[] = {20, 24, 28};
	assert(cycle.next(pages, 3, 24) == 28);
	assert(cycle.next(pages, 3, 28) == 20);
}

// Shift + Session: straight back, from any point in the cycle, once
static void back_goes_straight_back() {
	MenuPageCycle cycle;
	const int pages[] = {20, 24};
	assert(cycle.next(pages, 2, 3) == 20);
	assert(cycle.back(20) == 3);
	assert(cycle.back(3) == none);
}

// the bank changed mid-cycle: the new pages start, but back still goes to where it all started
static void new_pages_keep_the_start() {
	MenuPageCycle cycle;
	const int tm_pages[] = {20, 24};
	const int out_pages[] = {30, 31};
	assert(cycle.next(tm_pages, 2, 3) == 20);
	assert(cycle.next(out_pages, 2, 20) == 30);
	assert(cycle.return_page() == 3);
	assert(cycle.next(out_pages, 2, 30) == 31);
	assert(cycle.next(out_pages, 2, 31) == 3);
}

// moved away with the encoder mid-cycle: a press starts afresh from there
static void moving_away_starts_afresh() {
	MenuPageCycle cycle;
	const int pages[] = {20, 24};
	assert(cycle.next(pages, 2, 3) == 20);
	assert(cycle.next(pages, 2, 7) == 20);
	assert(cycle.return_page() == 7);
}

static void no_pages_does_nothing() {
	MenuPageCycle cycle;
	assert(cycle.next(nullptr, 0, 3) == none);
	assert(cycle.return_page() == none);
}

int main() {
	cycles_then_returns();
	single_page_toggles();
	already_on_a_page_without_a_start();
	back_goes_straight_back();
	new_pages_keep_the_start();
	moving_away_starts_afresh();
	no_pages_does_nothing();
	printf("menu page cycle tests passed\n");
	return 0;
}
