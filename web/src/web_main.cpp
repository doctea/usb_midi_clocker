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
#include "midi/midi_mapper_matrix_manager.h"

// uClock runs this far ahead of the real time, so each note can be scheduled for exactly when
// it's due, even though loop() only runs between the browser's animation frames.
static const uint32_t LOOKAHEAD_US = 30000;
uint32_t desktop_lookahead_us() {
	return LOOKAHEAD_US;
}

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

// Penfield has no pot, knobs, actions or patch file on the page yet: the page asks, and hides them.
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

// The page only hears what goes to the PC, and on the hardware nothing does by default. So the
// browser starts with the Euclidian drums (channel 10) and bass (channel 1) going there; the
// matrix can change that. (A project loaded later brings its own connections.)
static void connect_to_page() {
	midi_matrix_manager->connect("EucRhythms ch10", "PC : Host : 1");
	midi_matrix_manager->connect("EucRhythms ch1", "PC : Host : 1");
}

int main() {
	desktop_sd_set_root("/sd_card");	// in the browser's memory: lost when the page reloads
	setup();
	connect_to_page();
	frame();	// straight away, so the clock gets ahead before the first animation frame
	emscripten_set_main_loop(frame, 0, false);
	return 0;
}

#endif
