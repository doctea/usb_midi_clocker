#pragma once

#include <Arduino.h>
#include "Config.h"

#ifdef ENABLE_TURINGMACHINE

#include "bpm.h"

#include "behaviours/behaviour_base.h"

#include "sequencer/TuringMachine/TuringMachinePattern.h"
#include "sequencer/Base/Sequencer.h"
#include "outputs/output_processor.h"
#include "outputs/output.h"

#include "midi/midi_mapper_matrix_manager.h"
#include "session/lane_lock.h"
#include "session/lane_knobs.h"
#include "session/parameter_knob.h"
#include "session/function_knob.h"

#ifdef USE_UCLOCK
	#include "uclock.h"
#endif

const int NUM_TURINGMACHINE_PATTERNS = 4;

class VirtualBehaviour_TuringMachine : virtual public DeviceBehaviourUltimateBase {
	SimpleSequencer* sequencer = nullptr;
	MIDIOutputProcessor* output_processor = nullptr;
	MIDINoteOutput* outputs[NUM_TURINGMACHINE_PATTERNS] = {};

public:
	// for storing the next 3 source_ids (first is regular source_id variable in DeviceBehaviourUltimateBase) for the 4 TuringMachine patterns
	source_id_t source_ids[NUM_TURINGMACHINE_PATTERNS-1] = { -1, -1, -1 };

	VirtualBehaviour_TuringMachine() : DeviceBehaviourUltimateBase () {
		this->output_processor = new MIDIOutputProcessor(this);
		this->sequencer = new SimpleSequencer(output_processor->get_available_outputs());

		// Create TuringMachine pattern(s)
		for (int i = 0 ; i < NUM_TURINGMACHINE_PATTERNS ; i++) {
			char name[10];
			snprintf(name, 10, "TM %i", i+1);
			TuringMachinePattern* tm_pattern = new TuringMachinePattern(
				output_processor->get_available_outputs(),
				name,
				"Seqs"
			);
			char pattern_name[32];
			snprintf(pattern_name, 32, "TM Pattern %i", i+1);
			tm_pattern->set_path_segment(pattern_name);
			tm_pattern->set_steps(16);
			this->sequencer->add_pattern(tm_pattern);
		}

		// Add output nodes for multi-source routing via MIDI channels
		for (int i = 0 ; i < NUM_TURINGMACHINE_PATTERNS ; i++) {
			char label[32];
			snprintf(label, 32, "TuringMachine_%i", i+1);
			this->outputs[i] = new MIDINoteOutput(label, this, i+1);
			this->output_processor->addNode(this->outputs[i]);
		}

		output_processor->configure_sequencer(sequencer);
		// Note: SimpleSequencer doesn't have initialise_patterns() or reset_patterns()
		// Those methods are specific to EuclidianSequencer
		output_processor->setup_parameters();

		for (int i = 0 ; i < NUM_TURINGMACHINE_PATTERNS ; i++) {
			// Add each TuringMachinePattern to the ParameterManager's available inputs for parameter mapping
			parameter_manager->addInput(this->get_turing_pattern(i));
		}
	}

	TuringMachinePattern* get_turing_pattern(uint8_t index) {
		return static_cast<TuringMachinePattern*>(this->sequencer->get_pattern(index));
	}

	virtual const char* get_label() override {
		return (const char*)"Turing Machine";
	}

	virtual int getType() override {
		return BehaviourType::virt;
	}

	virtual bool transmits_midi_notes() override { return true; }

	// Session lane lock: freeze locks all patterns at once (a locked Turing pattern stops changing its notes,
	// and holds its steps and duration). There is no seed to lock, so Lock means Freeze here.
	virtual bool supports_lane_lock() override { return true; }
	virtual LaneLock get_lane_lock() override { return lane_lock_get(this->sequencer); }
	virtual void set_lane_lock(LaneLock lock) override {
		if (lock == LaneLock::Locked)
			lock = LaneLock::Frozen;
		lane_lock_set(this->sequencer, lock);
	}

	virtual void on_tick(uint32_t ticks) override {
		if (sequencer->is_running())
			sequencer->on_tick(ticks);
		if (output_processor->is_enabled())
			output_processor->process();
	};

	virtual void loop(uint32_t ticks) override {
		output_processor->loop();
		sequencer->on_loop(ticks);
	}

	virtual void release_outputs() override {
		sequencer->release_outputs();
	}

	// virtual void actualSendNoteOn(uint8_t note, uint8_t velocity, uint8_t channel) override {
	//     if (this->debug) Serial.printf(F("behaviour_turingmachine#actualSendNoteOn(\tchannel %i,\tnote %i,\tvelocity %i) with source_id %i\n"), channel, note, velocity, source_id);
	//     midi_matrix_manager->processNoteOn(this->source_id, note, velocity);
	// }

	// virtual void sendNoteOn(uint8_t note, uint8_t velocity, uint8_t channel) override {
	//     if (this->debug) Serial.printf(F("behaviour_turingmachine#sendNoteOn(\tchannel %i,\tnote %i,\tvelocity %i) with source_id %i\n"), channel, note, velocity, source_id);
	    
	virtual void actualSendNoteOn(uint8_t note, uint8_t velocity, uint8_t channel) override {
		// Route to appropriate matrix source based on channel
		if (channel>1 && channel <= NUM_TURINGMACHINE_PATTERNS) {
			midi_matrix_manager->processNoteOn(this->source_ids[channel - 2], note, velocity);
		} else {
			midi_matrix_manager->processNoteOn(this->source_id, note, velocity);
		}
	}

	// virtual void sendNoteOff(uint8_t note, uint8_t velocity, uint8_t channel) override {
	virtual void actualSendNoteOff(uint8_t note, uint8_t velocity, uint8_t channel) override {
		if (this->debug) Serial_printf(F("behaviour_turingmachine#sendNoteOff(\tchannel %i,\tnote %i,\tvelocity %i) with source_id %i\n"), channel, note, velocity, source_id);

		// Route to appropriate matrix source based on channel
		if (channel>1 && channel <= NUM_TURINGMACHINE_PATTERNS) {
			midi_matrix_manager->processNoteOff(this->source_ids[channel - 2], note, velocity);
		} else {
			midi_matrix_manager->processNoteOff(this->source_id, note, velocity);
		}
	}

	bool already_initialised = false;
	virtual ParameterList* initialise_parameters() override {
		Serial_printf("%s#initialise_parameters()...", this->get_label());
		if (already_initialised && this->parameters!=nullptr)
			return this->parameters;

		DeviceBehaviourUltimateBase::initialise_parameters();

		// Pattern parameters stay owned by their patterns (saved via the sequencer subtree), as with FlexiArp;
		// getParameters() is still called so they get registered with parameter_manager.
		for (unsigned int i = 0 ; i < sequencer->get_number_patterns() ; i++) {
			sequencer->get_pattern(i)->getParameters(i);
		}

		output_processor->setup_parameters();

		already_initialised = true;

		return parameters;
	}

	#ifdef ENABLE_SCREEN
		virtual MenuItemList* make_menu_items() override {
			MenuItemList* menuitems = DeviceBehaviourUltimateBase::make_menu_items();

			this->sequencer->make_menu_items(
				menu,
				0xFF,   // TODO: make proper CombinePageOption for TuringMachine (its different from Euclidians)
				"TuringMachine"
			);
			this->output_processor->create_menu_items(true, "TuringMachine outputs", "TuringMachine");

			return menuitems;
		}

		virtual bool show_dedicated_parameters_page() {
			return false;
		}
	#endif

	virtual void setup_saveable_settings() override {
		DeviceBehaviourUltimateBase::setup_saveable_settings();
		// Register sequencer as a child; sl_setup_all will call sequencer->setup_saveable_settings()
		register_child(this->sequencer);
		register_child(this->output_processor);
	}

	#ifdef ENABLE_PARAMETERS
		// Session device-knob pages: two patterns per page, then two outputs per page (see
		// docs/session-knobs.md). The rest are free, e.g. for a combined output later.
		static constexpr uint8_t things_per_page = 2;
		static constexpr uint8_t pattern_page_count = (NUM_TURINGMACHINE_PATTERNS + things_per_page - 1) / things_per_page;
		static constexpr uint8_t output_page_count = pattern_page_count;

		virtual uint8_t get_lane_knob_page_count() override {
			return pattern_page_count + output_page_count;
		}

		virtual bool get_lane_knob_page(uint8_t index, LaneKnobPage& page) override {
			if (index >= this->get_lane_knob_page_count())
				return false;
			this->build_lane_knobs();
			page = LaneKnobPage();
			page.name = this->page_names[index];
			if (index < pattern_page_count)
				return this->get_patterns_page(index, page);
			return this->get_outputs_page(index - pattern_page_count, page);
		}

		#ifdef ENABLE_SCREEN
			// each knob page's patterns' or outputs' menu pages, in order
			virtual uint8_t get_lane_knob_menu_pages(uint8_t index, page_t** pages, uint8_t capacity) override {
				const bool outputs_page = index >= pattern_page_count;
				uint8_t first = index * things_per_page;
				if (outputs_page)
					first = (index - pattern_page_count) * things_per_page;

				uint8_t count = 0;
				for (uint8_t half = 0; half < things_per_page && count < capacity; ++half) {
					const uint8_t thing = first + half;
					if (thing >= NUM_TURINGMACHINE_PATTERNS)
						break;
					page_t* page = nullptr;
					if (outputs_page) {
						if (this->outputs[thing] != nullptr)
							page = this->outputs[thing]->menu_page;
					} else {
						TuringMachinePattern* pattern = this->get_turing_pattern(thing);
						// the pattern's page, not its parameter input's (it is both, and each has a menu_page)
						if (pattern != nullptr)
							page = pattern->BasePattern::menu_page;
					}
					if (page != nullptr)
						pages[count++] = page;
				}
				return count;
			}
		#endif

	private:
		struct PatternKnobs {
			ParameterKnob* probability = nullptr;
			ParameterKnob* steps = nullptr;
			ParameterKnob* duration = nullptr;
			ParameterKnob* mutation_lock_amount = nullptr;
		};

		struct OutputKnobs {
			ParameterKnob* lowest = nullptr;
			ParameterKnob* highest = nullptr;
			FunctionKnob* limit_modes = nullptr;
			FunctionKnob* octave = nullptr;
		};

		PatternKnobs lane_pattern_knobs[NUM_TURINGMACHINE_PATTERNS];
		OutputKnobs lane_output_knobs[NUM_TURINGMACHINE_PATTERNS];
		char pattern_names[NUM_TURINGMACHINE_PATTERNS][8] = {};		// "TM 1": shown when a knob turns
		char output_names[NUM_TURINGMACHINE_PATTERNS][8] = {};		// "Out 1"
		char page_names[pattern_page_count + output_page_count][12] = {};
		bool lane_knobs_built = false;

		// A pattern's Parameter, e.g. "steps" finds "TM 0 steps" for the first pattern.
		FloatParameter* find_pattern_parameter(uint8_t index, const char* parameter_name) {
			TuringMachinePattern* pattern = this->get_turing_pattern(index);
			if (pattern == nullptr)
				return nullptr;
			ParameterList* parameters = pattern->getParameters(index);
			return find_parameter(parameters, pattern->make_parameter_label(parameter_name, index));
		}

		ParameterKnob* make_knob(
			FloatParameter* parameter,
			const char* label,
			const char* owner_label,
			bool whole_numbers
		) {
			if (parameter == nullptr)
				return nullptr;
			ParameterKnob* knob = new ParameterKnob(parameter, label, owner_label);
			if (whole_numbers)
				knob->value_step = whole_number_step(parameter);
			return knob;
		}

		// Parameters exist once setup is done, so the knobs are made on first use.
		void build_lane_knobs() {
			if (this->lane_knobs_built)
				return;
			this->lane_knobs_built = true;

			for (uint8_t index = 0; index < NUM_TURINGMACHINE_PATTERNS; ++index) {
				snprintf(this->pattern_names[index], sizeof(this->pattern_names[index]), "TM %u", static_cast<unsigned>(index + 1));
				snprintf(this->output_names[index], sizeof(this->output_names[index]), "Out %u", static_cast<unsigned>(index + 1));
				this->build_pattern_knobs(index);
				this->build_output_knobs(index);
			}

			for (uint8_t page = 0; page < pattern_page_count; ++page) {
				const unsigned first = page * things_per_page + 1;
				snprintf(this->page_names[page], sizeof(this->page_names[page]), "TM %u/%u", first, first + 1);
				snprintf(
					this->page_names[pattern_page_count + page],
					sizeof(this->page_names[pattern_page_count + page]),
					"Out %u/%u",
					first,
					first + 1
				);
			}
		}

		void build_pattern_knobs(uint8_t index) {
			PatternKnobs& knobs = this->lane_pattern_knobs[index];
			const char* owner = this->pattern_names[index];
			knobs.probability = this->make_knob(this->find_pattern_parameter(index, "probability"), "Probability", owner, false);
			knobs.steps = this->make_knob(this->find_pattern_parameter(index, "steps"), "Steps", owner, true);
			knobs.duration = this->make_knob(this->find_pattern_parameter(index, "duration"), "Duration", owner, true);
			knobs.mutation_lock_amount = this->make_knob(
				this->find_pattern_parameter(index, "mutlock amt"),
				"Mutation lock amount",
				owner,
				true
			);
		}

		// What happens to notes outside low..high, at each end: drop them, or wrap them by octaves.
		// One knob for both ends: 0 = both drop, 1 = low wraps, 2 = high wraps, 3 = both wrap.
		static double get_limit_modes(void* context) {
			MIDINoteOutput* output = static_cast<MIDINoteOutput*>(context);
			int modes = 0;
			if (output->getLowestNoteMode() == NOTE_LIMIT_MODE::TRANSPOSE)
				modes += 1;
			if (output->getHighestNoteMode() == NOTE_LIMIT_MODE::TRANSPOSE)
				modes += 2;
			return modes;
		}

		static void set_limit_modes(void* context, double value) {
			MIDINoteOutput* output = static_cast<MIDINoteOutput*>(context);
			const int modes = static_cast<int>(value + 0.5);
			NOTE_LIMIT_MODE lowest = NOTE_LIMIT_MODE::IGNORE;
			if (modes & 1)
				lowest = NOTE_LIMIT_MODE::TRANSPOSE;
			NOTE_LIMIT_MODE highest = NOTE_LIMIT_MODE::IGNORE;
			if (modes & 2)
				highest = NOTE_LIMIT_MODE::TRANSPOSE;
			output->setLowestNoteMode(lowest);
			output->setHighestNoteMode(highest);
		}

		static void format_limit_modes(double value, char* buffer, size_t capacity) {
			static const char* const names[4] = {
				"lo drop, hi drop",
				"lo wrap, hi drop",
				"lo drop, hi wrap",
				"lo wrap, hi wrap"
			};
			int modes = static_cast<int>(value + 0.5);
			if (modes < 0)
				modes = 0;
			else if (modes > 3)
				modes = 3;
			snprintf(buffer, capacity, "%s", names[modes]);
		}

		void build_output_knobs(uint8_t index) {
			MIDINoteOutput* output = this->outputs[index];
			if (output == nullptr)
				return;
			OutputKnobs& knobs = this->lane_output_knobs[index];
			const char* owner = this->output_names[index];

			ParameterList* parameters = output->get_parameters();
			knobs.lowest = this->make_knob(find_parameter(parameters, "Lowest note"), "Lowest note", owner, true);
			knobs.highest = this->make_knob(find_parameter(parameters, "Highest note"), "Highest note", owner, true);

			knobs.limit_modes = new FunctionKnob(
				"Limits",
				owner,
				get_limit_modes,
				set_limit_modes,
				output,
				0,
				3
			);
			knobs.limit_modes->formatter = format_limit_modes;

			knobs.octave = new FunctionKnob(
				"Octave",
				owner,
				[](void* context) -> double {
					return static_cast<MIDINoteOutput*>(context)->get_octave();
				},
				[](void* context, double value) {
					static_cast<MIDINoteOutput*>(context)->set_octave(static_cast<int_fast8_t>(value + 0.5));
				},
				output,
				0,
				10
			);
		}

		static void place_knob(LaneKnob& slot, DirectControlHost* host, const DirectControl* control, const char* short_label) {
			if (
				host == nullptr
				|| control == nullptr
			)
				return;
			slot = LaneKnob(host, control, short_label);
		}

		// top row: the first pattern, bottom row: the second; each probability, steps, duration, mutation lock
		bool get_patterns_page(uint8_t page_index, LaneKnobPage& page) {
			for (uint8_t half = 0; half < things_per_page; ++half) {
				const uint8_t index = page_index * things_per_page + half;
				if (index >= NUM_TURINGMACHINE_PATTERNS)
					break;
				PatternKnobs& knobs = this->lane_pattern_knobs[index];
				LaneKnob* row = &page.knobs[half * LaneKnobPage::knobs_per_row];
				place_knob(row[0], knobs.probability, knobs.probability, "Prob");
				place_knob(row[1], knobs.steps, knobs.steps, "Steps");
				place_knob(row[2], knobs.duration, knobs.duration, "Dur");
				place_knob(row[3], knobs.mutation_lock_amount, knobs.mutation_lock_amount, "MLAmt");
				#ifdef ENABLE_SCREEN
					// flash in the pattern's colour, as in its menu pages
					TuringMachinePattern* pattern = this->get_turing_pattern(index);
					if (pattern != nullptr) {
						for (uint8_t knob = 0; knob < LaneKnobPage::knobs_per_row; ++knob)
							row[knob].set_colour(pattern->get_colour());
					}
				#endif
			}
			return true;
		}

		// top row: the first output, bottom row: the second; each low, high, limit modes, octave.
		// Freezing the lane holds the patterns, not the outputs, so these are never held by it.
		bool get_outputs_page(uint8_t page_index, LaneKnobPage& page) {
			for (uint8_t half = 0; half < things_per_page; ++half) {
				const uint8_t index = page_index * things_per_page + half;
				if (index >= NUM_TURINGMACHINE_PATTERNS)
					break;
				OutputKnobs& knobs = this->lane_output_knobs[index];
				LaneKnob* row = &page.knobs[half * LaneKnobPage::knobs_per_row];
				place_knob(row[0], knobs.lowest, knobs.lowest, "Low");
				place_knob(row[1], knobs.highest, knobs.highest, "High");
				place_knob(row[2], knobs.limit_modes, knobs.limit_modes, "Mode");
				place_knob(row[3], knobs.octave, knobs.octave, "Oct");
				for (uint8_t knob = 0; knob < LaneKnobPage::knobs_per_row; ++knob)
					row[knob].frozen_with_lane = false;
			}
			return true;
		}
	#endif


};


extern VirtualBehaviour_TuringMachine* behaviour_turingmachine;

#endif
