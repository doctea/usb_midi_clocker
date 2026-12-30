// Browser build: what the page adds to Penfield. Knobs (each a modulation source), buttons for
// the transport, and a starting state that makes some sound on a fresh start.
#ifdef __EMSCRIPTEN__

#include <Arduino.h>
#include <emscripten.h>

#include "Config.h"
#include "desktop_hooks.h"
#include "desktop_host.h"

#include "ParameterManager.h"
#include "conductor.h"
#include "bpm.h"
#include "taptempo.h"
#include "parameter_inputs/AnalogParameterInputBase.h"

#include "midi/midi_mapper_matrix_manager.h"
#include "behaviours/behaviour_acid.h"
#include "project_index.h"
#ifdef ENABLE_ARRANGER
	#include "arranger.h"
#endif

extern ParameterManager *parameter_manager;
extern TapTempoTracker *tapper;

// ─── knobs

// A knob on the page as a modulation source: its analog pin, 0..1023, read as 0..1. (Like
// VoltageParameterInput, without a voltage source: those need ENABLE_CV_INPUT, which would bring
// in the CV input hardware too.)
class KnobParameterInput : public AnalogParameterInputBase<float> {
	public:
	uint8_t pin;

	KnobParameterInput(char *name, const char *group_name, uint8_t pin)
		: AnalogParameterInputBase<float>(name, group_name, 0.002f, UNIPOLAR) {
		this->pin = pin;
	}

	virtual void read() override {
		const float value = desktop_get_analog(this->pin) / 1023.0f;
		if (!this->is_significant_change(value, this->lastValue))
			return;
		this->lastValue = this->currentValue;
		this->currentValue = value;
		#ifdef PARAMETER_INPUTS_USE_CALLBACKS
			this->on_value_read(this->get_normal_value(value, UNIPOLAR));
		#endif
	}
};

// Each knob is an analog pin read as a modulation source, connected at 100% to its parameter.
// Most move their parameter's own value to its minimum, so the knob covers the whole range, and
// start where the parameter was. The Harmony ones are centred instead: they start in the middle
// and move the key, scale or chord either way from what's set (a progression's chord, say),
// because Penfield's harmony parameters keep their own value under modulation. Knobs with no
// parameter are free: assign them in a parameter's slots.
struct KnobMapping {
	const char *label;
	const char *bank;
	const char *parameter;
	int occurrence;		// Euclidian and FlexiArp both have "Global density 0"...: 0 is the first
	bool centred;
};

static const KnobMapping KNOBS[] = {
	{ "Group 1",	"Rhythm",	"Global density 0",	0,	false },	// the Euclidian sequencer's
	{ "Group 2",	"Rhythm",	"Global density 1",	0,	false },
	{ "Group 3",	"Rhythm",	"Global density 2",	0,	false },
	{ "Group 4",	"Rhythm",	"Global density 3",	0,	false },
	{ "Density",	"Rhythm",	"Master density",	0,	false },
	{ "Mutation",	"Rhythm",	"Mutation amount",	0,	false },
	{ "Swing",	"Rhythm",	"Shuffle amount 0",	0,	false },
	{ "Density",	"Arps",	"Master density",	1 ,	false },	// FlexiArp's
	{ "Mutation",	"Arps",	"Mutation amount",	1 ,	false },
	{ "TM 1",	"Turing",	"TM 1 probability",	0,	false },
	{ "TM 2",	"Turing",	"TM 2 probability",	0,	false },
	{ "TM 3",	"Turing",	"TM 3 probability",	0,	false },
	{ "TM 4",	"Turing",	"TM 4 probability",	0,	false },
	{ "Gate",	"Acid",	"Acid 1 gate",	0,	false },
	{ "Transpose",	"Acid",	"Acid 1 transpose",	0,	false },
	{ "Key",	"Harmony",	"Root Note",	0,	true },
	{ "Scale",	"Harmony",	"Mode",	0,	true },
	{ "Walk",	"Harmony",	"Harmony walk",	0,	true },
	{ "Degree",	"Harmony",	"Chord Degree",	0,	true },
	{ "Type",	"Harmony",	"Chord Type",	0,	true },
	{ "Inversion",	"Harmony",	"Chord Inversion",	0,	true },
	{ "User 1",	"User",	nullptr,	0,	false },
	{ "User 2",	"User",	nullptr,	0,	false },
	{ "User 3",	"User",	nullptr,	0,	false },
	{ "User 4",	"User",	nullptr,	0,	false },
	{ "User 5",	"User",	nullptr,	0,	false },
	{ "User 6",	"User",	nullptr,	0,	false },
	{ "User 7",	"User",	nullptr,	0,	false },
	{ "User 8",	"User",	nullptr,	0,	false },
};
static const unsigned NUM_KNOBS = sizeof(KNOBS) / sizeof(KNOBS[0]);
static const uint8_t KNOB_PIN_BASE = 40;	// pins nothing else uses
static BaseParameterInput *knob_inputs[NUM_KNOBS];

// The input's name in the menus: "Rhythm Density", "User 1"
static char knob_input_names[NUM_KNOBS][24];

// Called by setup() (include/desktop_hooks.h): before the menus, so the knobs get input pages.
void desktop_setup_parameter_inputs() {
	for (unsigned i = 0; i < NUM_KNOBS; i++) {
		const char *group = "Knobs";
		if (KNOBS[i].parameter == nullptr) {
			group = "User knobs";
			snprintf(knob_input_names[i], sizeof(knob_input_names[i]), "%s", KNOBS[i].label);
		} else {
			snprintf(knob_input_names[i], sizeof(knob_input_names[i]), "%s %s", KNOBS[i].bank, KNOBS[i].label);
		}
		knob_inputs[i] = parameter_manager->addInput(
			new KnobParameterInput(
				knob_input_names[i],
				group,
				KNOB_PIN_BASE + i
			)
		);
	}
}

static FloatParameter *find_parameter(const char *name, int occurrence) {
	int found = 0;
	for (FloatParameter *parameter : *parameter_manager->available_parameters) {
		if (strcmp(parameter->label, name) != 0)
			continue;
		if (found == occurrence)
			return parameter;
		found++;
	}
	return nullptr;
}

// Penfield fills every slot with a default source at 0%, so take the last slot that's at 0%: the
// others stay free for assigning in the menus. -1 if they're all in use.
static int find_unused_slot(FloatParameter *parameter) {
	for (int slot = MAX_SLOT_CONNECTIONS - 1; slot >= 0; slot--) {
		if (
			parameter->connections[slot].parameter_input == nullptr
			|| parameter->connections[slot].amount == 0.0f
		)
			return slot;
	}
	return -1;
}

// MIDI learn: open a slot's L, then turn a knob, and the knob becomes that slot's source.
static void on_knob_turned(int index) {
	const DesktopKnob *knob = desktop_get_knob(index);
	if (knob == nullptr)
		return;
	const int i = knob->pin - KNOB_PIN_BASE;
	if (
		i < 0
		|| i >= (int)NUM_KNOBS
	)
		return;
	parameter_manager->propose_midi_learn(knob_inputs[i]);
}

// After setup(): the parameters all exist by then. Every entry gets a knob, in order.
static void connect_knobs() {
	for (unsigned i = 0; i < NUM_KNOBS; i++) {
		FloatParameter *parameter = nullptr;
		if (KNOBS[i].parameter != nullptr) {
			parameter = find_parameter(KNOBS[i].parameter, KNOBS[i].occurrence);
			if (parameter == nullptr)
				Serial_printf("web: no parameter '%s' for knob %s %s\n", KNOBS[i].parameter, KNOBS[i].bank, KNOBS[i].label);
		}
		int slot = -1;
		if (parameter != nullptr) {
			slot = find_unused_slot(parameter);
			if (slot < 0)
				Serial_printf("web: no free slot on '%s' for knob %s %s\n", KNOBS[i].parameter, KNOBS[i].bank, KNOBS[i].label);
		}
		if (slot < 0) {
			desktop_add_knob(KNOBS[i].label, KNOBS[i].bank, KNOB_PIN_BASE + i, 0.0f);
			continue;
		}
		parameter->set_slot_input(slot, knob_inputs[i]);
		parameter->set_slot_amount(slot, 1.0f);
		if (KNOBS[i].centred) {
			// the middle is no change; either way moves up to half the range from the parameter's value
			desktop_add_knob(KNOBS[i].label, KNOBS[i].bank, KNOB_PIN_BASE + i, 0.5f);
			parameter->set_slot_polarity(slot, MOD_SLOT_UNI_CENTERED);
			continue;
		}
		desktop_add_knob(KNOBS[i].label, KNOBS[i].bank, KNOB_PIN_BASE + i, parameter->getCurrentNormalValue());
		parameter->updateValueFromNormal(0.0f);
	}
	desktop_set_knob_turned_callback(on_knob_turned);
}

// ─── buttons

static void play_or_stop() {
	if (conductor->is_playing())
		conductor->stop();
	else
		clock_continue();
}

static void restart_at_next_bar() {
	set_restart_on_next_bar(true);
}

static void tap_tempo() {
	tapper->clock_tempo_tap();
}

static void panic() {
	midi_matrix_manager->stop_all_notes_force();
}

// Wipes the browser's copy of the SD card and reloads (web/idbfs.js)
static void start_afresh() {
	EM_ASM({
		if (Module.kipple_start_afresh)
			Module.kipple_start_afresh();
	});
}

static void add_actions() {
	desktop_add_action("Play/Stop", play_or_stop);
	desktop_add_action("Restart", restart_at_next_bar);
	desktop_add_action("Tap tempo", tap_tempo);
	desktop_add_action("Panic", panic);
	desktop_add_action("Start afresh", start_afresh);
}

// ─── a starting state

// The page only hears what goes to the PC, and on the hardware nothing does by default. So a
// fresh start routes a few parts there, each on its own channel: the page gives each channel its
// own voice and Mix knob (web/page-config.js).
struct PageRoute {
	const char *source;
	uint8_t channel;
	bool in_key;		// quantise to the scale on the way
};

static const PageRoute PAGE_ROUTES[] = {
	{ "EucRhythms ch10",	10,	false },	// drums
	{ "EucRhythms ch1",	1,	false },
	{ "Acid Out A",	2,	false },
	{ "TM Out A",	3,	true },
	{ "TM Out D",	4,	true },
	{ "Flexi All",	5,	false },	// FlexiArp picks chord notes itself
};

static void route_to_page(const PageRoute &route) {
	const source_id_t source = midi_matrix_manager->get_source_id_for_handle(route.source);
	const target_id_t target = midi_matrix_manager->get_target_id_for_handle("PC : Host : 1");
	if (
		source < 0
		|| target < 0
	) {
		Serial_printf("web: can't route %s to the page\n", route.source);
		return;
	}
	midi_matrix_manager->connect(source, target);
	MIDIConnectionPolicy policy;
	policy.fixed_channel = route.channel;
	if (route.in_key)
		policy.quantise_mode = MIDIConnectionQuantiseMode::FORCE_SCALE;
	midi_matrix_manager->set_connection_policy(source, target, policy);
}

// Only when there's no saved project: a project brings its own routing and patterns.
static void set_up_fresh_start() {
	if (project_index.count() > 0)
		return;
	behaviour_acid->generate_all_patterns();
	// a chord to start on (the Conductor has none until a progression sets one), so FlexiArp
	// spreads a chord and not the scale; the Harmony Degree knob moves it from here
	conductor->set_chord_degree(1);
	#ifdef ENABLE_ARRANGER
		// and a progression: new chords for the section the arranger loops, from the next bar
		arranger->randomise_section(arranger->current_section);
	#endif
	for (const PageRoute &route : PAGE_ROUTES)
		route_to_page(route);
}

// ─── called by web_main.cpp

void web_after_setup() {
	connect_knobs();
	add_actions();
	set_up_fresh_start();
}

#endif
