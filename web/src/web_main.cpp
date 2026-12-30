// Browser build: Penfield in a web page, built with Emscripten (pio run -e web; see web/README.md).
//
// The page (kipple-replicant's web/kipple.js) calls the kipple_* functions below to turn the
// encoder and press buttons, reads the screen through kipple_framebuffer(), and gets each MIDI
// message Penfield sends to the PC (the "PC : Host" outputs) through
// Module.onMidi(status, data1, data2, due_in_ms).
#ifdef __EMSCRIPTEN__

#include <Arduino.h>
#include <emscripten.h>
#include <uClock.h>

#include "Config.h"
#include "ILI9341_t3n.h"
#include "desktop_host.h"
#include "desktop_sd.h"
#include "desktop_serial.h"
#include "USBHost_t36.h"

void web_after_setup();	// web_penfield.cpp: knobs, buttons, a starting state

// uClock runs this far ahead of the real time, so each note can be scheduled for exactly when
// it's due, even though loop() only runs between the browser's animation frames.
static const uint32_t LOOKAHEAD_US = 30000;
uint32_t desktop_lookahead_us() {
	return LOOKAHEAD_US;
}

// Where web/idbfs.js mounted this page's SD card
EM_JS(char *, kipple_js_sd_root, (), {
	const root = Module.kipple_sd_root || '/sd_card';
	const size = lengthBytesUTF8(root) + 1;
	const pointer = _malloc(size);
	stringToUTF8(root, pointer, size);
	return pointer;
});

EM_JS(void, kipple_js_midi, (int status, int data1, int data2, double due_in_ms), {
	if (Module.onMidi)
		Module.onMidi(status, data1, data2, due_in_ms);
});

// Notes come from uClock's tick callback, while it runs ahead: due_in_ms says when the tick was
// due. Messages that don't come from a tick (a menu action, say) can have an old due time,
// which comes out negative: the page plays those straight away.
void desktop_midi_send(uint8_t status, uint8_t data1, uint8_t data2) {
	const int32_t due_in_us = (int32_t)(uClock.getTickDueMicros() - micros());
	kipple_js_midi(
		status,
		data1,
		data2,
		due_in_us / 1000.0
	);
}

extern "C" {

EMSCRIPTEN_KEEPALIVE void kipple_turn(int clicks) {
	desktop_encoder_position() += clicks * ENCODER_STEP_DIVISOR;
}

// which: 0 = Push (the encoder's switch), 1 = Back, 2 = Select (the right-hand button)
EMSCRIPTEN_KEEPALIVE void kipple_button(int which, int down) {
	uint8_t pin = PIN_BUTTON_A;
	if (which == 1)
		pin = PIN_BUTTON_B;
	else if (which == 2)
		pin = PIN_BUTTON_C;
	int level = HIGH;	// the buttons pull to GND when pressed
	if (down)
		level = LOW;
	desktop_set_pin(pin, level);
}

// ─── USB MIDI devices: the page plugs Web MIDI ports into Penfield's USB slots

// What Penfield sends to a plugged-in device, for the page to send to its Web MIDI output
EM_JS(void, kipple_js_usb_send, (int slot, const uint8_t *bytes, int length), {
	if (Module.onUsbMidi)
		Module.onUsbMidi(slot, HEAPU8.slice(bytes, bytes + length));
});

static void usb_send(int slot, const uint8_t *bytes, size_t length) {
	kipple_js_usb_send(slot, bytes, (int)length);
}

// The page writes each message from a device here, then calls kipple_usb_feed()
static uint8_t usb_message[1024];

EMSCRIPTEN_KEEPALIVE int kipple_usb_slot_count() {
	return desktop_usb_slot_count();
}
EMSCRIPTEN_KEEPALIVE int kipple_usb_slot_used(int slot) {
	return desktop_usb_slot_used(slot);
}
EMSCRIPTEN_KEEPALIVE int kipple_usb_plug(int slot, int vendor, int product, const char *name) {
	return desktop_usb_plug(slot, vendor, product, name);
}
EMSCRIPTEN_KEEPALIVE void kipple_usb_unplug(int slot) {
	desktop_usb_unplug(slot);
}
EMSCRIPTEN_KEEPALIVE uint8_t *kipple_usb_buffer() {
	return usb_message;
}
EMSCRIPTEN_KEEPALIVE int kipple_usb_buffer_size() {
	return sizeof(usb_message);
}
EMSCRIPTEN_KEEPALIVE void kipple_usb_feed(int slot, int length) {
	if (
		length <= 0
		|| length > (int)sizeof(usb_message)
	)
		return;
	desktop_usb_feed(slot, usb_message, length);
}

// A line typed into the page's console, for the serial console (include/debug_console.h)
EMSCRIPTEN_KEEPALIVE void kipple_serial_input(const char *line) {
	desktop_serial_feed(line, strlen(line));
	desktop_serial_feed("\n", 1);
}

// Penfield has no pot or single patch file (its projects are saved on the card): the page asks,
// and hides them.
EMSCRIPTEN_KEEPALIVE void kipple_pot(int value) {
}
EMSCRIPTEN_KEEPALIVE int kipple_knob_count() {
	return desktop_knob_count();
}
EMSCRIPTEN_KEEPALIVE const char *kipple_knob_label(int index) {
	const DesktopKnob *knob = desktop_get_knob(index);
	if (knob == nullptr)
		return "";
	return knob->label;
}
EMSCRIPTEN_KEEPALIVE const char *kipple_knob_bank(int index) {
	const DesktopKnob *knob = desktop_get_knob(index);
	if (knob == nullptr)
		return "";
	return knob->bank;
}
EMSCRIPTEN_KEEPALIVE float kipple_knob_initial(int index) {
	const DesktopKnob *knob = desktop_get_knob(index);
	if (knob == nullptr)
		return 0.0f;
	return knob->initial;
}
EMSCRIPTEN_KEEPALIVE float kipple_knob_position(int index) {
	const DesktopKnob *knob = desktop_get_knob(index);
	if (knob == nullptr)
		return 0.0f;
	return desktop_get_analog(knob->pin) / 1023.0f;
}
EMSCRIPTEN_KEEPALIVE void kipple_knob(int index, float value) {
	desktop_turn_knob(index, value);
}
EMSCRIPTEN_KEEPALIVE int kipple_action_count() {
	return desktop_action_count();
}
EMSCRIPTEN_KEEPALIVE const char *kipple_action_label(int index) {
	return desktop_action_label(index);
}
EMSCRIPTEN_KEEPALIVE void kipple_action(int index) {
	desktop_run_action(index);
}
EMSCRIPTEN_KEEPALIVE const char *kipple_patch_file() {
	return "";
}
EMSCRIPTEN_KEEPALIVE int kipple_patch_save() {
	return 0;
}
EMSCRIPTEN_KEEPALIVE int kipple_patch_load() {
	return 0;
}

// The screen as 16-bit RGB565 pixels, or null before Penfield has drawn anything.
EMSCRIPTEN_KEEPALIVE uint16_t *kipple_framebuffer() {
	ILI9341_t3n *screen = desktop_get_screen();
	if (screen == nullptr)
		return nullptr;
	return screen->getFrameBuffer();
}

EMSCRIPTEN_KEEPALIVE int kipple_width() {
	ILI9341_t3n *screen = desktop_get_screen();
	if (screen == nullptr)
		return 0;
	return screen->width();
}

EMSCRIPTEN_KEEPALIVE int kipple_height() {
	ILI9341_t3n *screen = desktop_get_screen();
	if (screen == nullptr)
		return 0;
	return screen->height();
}

}	// extern "C"

// Called once per animation frame: run Penfield for a few milliseconds, with uClock running
// ahead, then hand back to the browser so the page stays responsive.
static void frame() {
	const uint32_t start = millis();
	do {
		loop();
		uClock.run(micros() + LOOKAHEAD_US);
	} while (millis() - start < 4);
}

int main() {
	// web/idbfs.js has put the saved card in place before main runs, and keeps it saved
	char *sd_root = kipple_js_sd_root();
	desktop_sd_set_root(sd_root);
	free(sd_root);
	desktop_usb_set_send_callback(usb_send);
	setup();
	web_after_setup();
	frame();	// straight away, so the clock gets ahead before the first animation frame
	emscripten_set_main_loop(frame, 0, false);
	return 0;
}

#endif
