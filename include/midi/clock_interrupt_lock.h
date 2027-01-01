#pragma once

#include <stdint.h>

// Holds off the clock interrupt until the end of the scope, so that main-loop code can change something
// that the clock's tick also uses. A tick that comes due in the meantime runs straight afterwards.
//
// Use this rather than ATOMIC_BLOCK around anything that sends MIDI. Sending can wait for room in a
// buffer, and with every interrupt off that wait might never end: millis() stops, so timeouts do too.
// This leaves the millisecond timer and serial ports running, the same as inside a clock tick.
//
// Locks can be nested, and do nothing inside the clock's own tick. In the desktop sim and the web build
// ticks don't interrupt the main loop, so there it does nothing.
class ClockInterruptLock {
	public:
		#if defined(__IMXRT1062__)
			ClockInterruptLock() {
				__asm__ volatile("mrs %0, basepri" : "=r" (previous_mask));
				// basepri_max only ever raises the mask, so this can't undo a stricter one
				__asm__ volatile("msr basepri_max, %0" : : "r" (CLOCK_INTERRUPT_PRIORITY) : "memory");
				__asm__ volatile("dsb\n\tisb" : : : "memory");
			}
			~ClockInterruptLock() {
				__asm__ volatile("msr basepri, %0" : : "r" (previous_mask) : "memory");
			}
		#else
			ClockInterruptLock() {}
			~ClockInterruptLock() {}
		#endif

		ClockInterruptLock(const ClockInterruptLock&) = delete;
		ClockInterruptLock& operator=(const ClockInterruptLock&) = delete;

	private:
		#if defined(__IMXRT1062__)
			// what uClock gives its timer (uClock's src/platforms/teensy.h); keep them the same
			static const uint32_t CLOCK_INTERRUPT_PRIORITY = 80;
			uint32_t previous_mask;
		#endif
};
