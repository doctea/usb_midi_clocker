/* Teensyduino Core Library
 * http://www.pjrc.com/teensy/
 * Copyright (c) 2018 PJRC.COM, LLC.
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to
 * the following conditions:
 *
 * 1. The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS
 * BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN
 * ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */
// Teensy only: the desktop sim uses the standard operator new/delete.
#ifdef __arm__

#include <stdlib.h>
#include <new>

#include "wiring.h"
#include "alloc_counter.h"

#if !defined(__EXCEPTIONS)
namespace std {
    [[noreturn]] void __throw_bad_function_call()
    {
        abort();
    }
}
#endif

// Replacement functions that use EXTMEM instead of RAM2 for new/delete

// with thanks to KurtE and Beermat 
// https://forum.pjrc.com/index.php?threads/putting-objects-instantiated-with-new-into-extmem-instead-of-ram2.76731/

#define RESERVE_RAM2 65536        // keep 64k of RAM2 reserved
//#define RESERVE_RAM2 32768        // keep 32k of RAM2 reserved
extern unsigned long _heap_start;
extern unsigned long _heap_end;
extern char *__brkval;

// Counted so that a piece of code's allocations can be measured (include/alloc_counter.h)
static volatile uint32_t count_news = 0;
static volatile uint32_t count_news_in_psram = 0;
static volatile uint32_t count_deletes = 0;

AllocCounts alloc_counts_now()
{
    AllocCounts counts;
    counts.news = count_news;
    counts.news_in_psram = count_news_in_psram;
    counts.deletes = count_deletes;
    return counts;
}

void * operator new(size_t size)
{
    count_news = count_news + 1;
    if ((char *)&_heap_end - __brkval > (unsigned long)RESERVE_RAM2+size) {
        void * new_obj = malloc(size);
        if (new_obj) return new_obj;
    }
    count_news_in_psram = count_news_in_psram + 1;
    return extmem_malloc(size);
}

void * operator new[](size_t size)
{
    count_news = count_news + 1;
    if ((char *)&_heap_end - __brkval > (unsigned long)RESERVE_RAM2+size) {
        void * new_obj = malloc(size);
        if (new_obj) return new_obj;
    }
    count_news_in_psram = count_news_in_psram + 1;
    return extmem_malloc(size);
}

void * operator new(size_t size, const std::nothrow_t &) noexcept
{
    return ::operator new(size);
}

void * operator new[](size_t size, const std::nothrow_t &) noexcept
{
    return ::operator new[](size);
}

void operator delete(void * ptr)
{
    count_deletes = count_deletes + 1;
    if ((uint32_t) ptr >= 0x70000000) {
        extmem_free(ptr);
    } else {
        free(ptr);
    }
}

void operator delete[](void * ptr)
{
    count_deletes = count_deletes + 1;
    if ((uint32_t) ptr >= 0x70000000) {
        extmem_free(ptr);
    } else {
        free(ptr);
    }
}

void operator delete(void * ptr, size_t size)
{
    count_deletes = count_deletes + 1;
    if ((uint32_t) ptr >= 0x70000000) {
        extmem_free(ptr);
    } else {
        free(ptr);
    }
}

void operator delete[](void * ptr, size_t size)
{
    count_deletes = count_deletes + 1;
    if ((uint32_t) ptr >= 0x70000000) {
        extmem_free(ptr);
    } else {
        free(ptr);
    }
}

#else

#include "alloc_counter.h"

// Off the Teensy (desktop sim, browser) operator new isn't replaced, so nothing is counted.
AllocCounts alloc_counts_now() {
	return AllocCounts();
}

#endif // __arm__
