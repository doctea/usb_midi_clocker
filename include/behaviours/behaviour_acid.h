#pragma once

#include <Arduino.h>
#include "Config.h"

#ifdef ENABLE_ACID

// TB-303 style sequencer: four AcidPatterns (seqlib, ported from Aciduino), each with its own output
// and matrix source.

#include "bpm.h"

#include "behaviours/behaviour_base.h"

#include "sequencer/Acid/AcidPattern.h"
#include "sequencer/Base/Sequencer.h"
#include "outputs/output_processor.h"
#include "outputs/output_midi.h"

#include "midi/midi_mapper_matrix_manager.h"
#include "session/lane_lock.h"

const int NUM_ACID_PATTERNS = 4;

class VirtualBehaviour_Acid : virtual public DeviceBehaviourUltimateBase {
	SimpleSequencer* sequencer = nullptr;
	MIDIOutputProcessor* output_processor = nullptr;

	source_id_t get_source_id_for_channel(uint8_t channel) {
		if (channel > 1 && channel <= NUM_ACID_PATTERNS)
			return this->source_ids[channel - 2];
		return this->source_id;
	}

public:
	// the first pattern uses source_id from DeviceBehaviourUltimateBase; these are for the rest
	source_id_t source_ids[NUM_ACID_PATTERNS - 1] = { -1, -1, -1 };
	// "Acid All": every output's notes as well, to route them all with one connection
	source_id_t all_source_id = -1;

	VirtualBehaviour_Acid() : DeviceBehaviourUltimateBase() {
		this->output_processor = new MIDIOutputProcessor(this);
		this->sequencer = new SimpleSequencer(output_processor->get_available_outputs());

		for (int i = 0; i < NUM_ACID_PATTERNS; ++i) {
			char label[32];
			snprintf(label, sizeof(label), "Acid Out %c", 'A' + i);
			MIDINoteOutput* output = new MIDINoteOutput(label, this, i + 1);
			output->set_octave(0);		// patterns hold real MIDI notes
			this->output_processor->addNode(output);

			AcidPattern* pattern = new AcidPattern(output_processor->get_available_outputs());
			snprintf(label, sizeof(label), "Acid Pattern %i", i + 1);
			pattern->set_path_segment(label);
			this->sequencer->add_pattern(pattern);
		}

		output_processor->configure_sequencer(sequencer);
		output_processor->setup_parameters();
	}

	virtual const char* get_label() override {
		return "Acid";
	}

	// A new line in each pattern, as each pattern's Generate does
	void generate_all_patterns() {
		for (unsigned int i = 0; i < sequencer->get_number_patterns(); ++i)
			static_cast<AcidPattern*>(sequencer->get_pattern(i))->generate();
	}

	virtual int getType() override {
		return BehaviourType::virt;
	}

	virtual bool transmits_midi_notes() override { return true; }

	// Session: can go on a lane (session/session_lanes.h)
	virtual LaneRole get_lane_role() override {
		return LaneRole::Generator;
	}

	// As with Turing, there is no seed to lock, so Lock means Freeze.
	virtual bool supports_lane_lock() override { return true; }
	virtual LaneLock get_lane_lock() override { return lane_lock_get(this->sequencer); }
	virtual void set_lane_lock(LaneLock lock) override {
		if (lock == LaneLock::Locked)
			lock = LaneLock::Frozen;
		lane_lock_set(this->sequencer, lock);
	}

	// Session clips hold the settings and the notes. The lane is unfrozen while a clip is applied, so
	// it's heard, then frozen again on the clip's notes.
	LaneLock lock_before_clip = LaneLock::Unlocked;

	virtual void begin_clip_launch() override {
		this->lock_before_clip = this->get_lane_lock();
		if (this->lock_before_clip != LaneLock::Unlocked)
			this->set_lane_lock(LaneLock::Unlocked);
	}

	virtual void end_clip_launch() override {
		if (this->lock_before_clip != LaneLock::Unlocked)
			this->set_lane_lock(this->lock_before_clip);
	}

	virtual void on_tick(uint32_t ticks) override {
		if (sequencer->is_running())
			sequencer->on_tick(ticks);
		if (output_processor->is_enabled())
			output_processor->process();
	}

	virtual void loop(uint32_t ticks) override {
		output_processor->loop();
		sequencer->on_loop(ticks);
	}

	virtual void release_outputs() override {
		sequencer->release_outputs();
	}

	virtual void actualSendNoteOn(uint8_t note, uint8_t velocity, uint8_t channel) override {
		midi_matrix_manager->processNoteOn(this->get_source_id_for_channel(channel), note, velocity);
		if (this->all_source_id >= 0)
			midi_matrix_manager->processNoteOn(this->all_source_id, note, velocity);
	}

	virtual void actualSendNoteOff(uint8_t note, uint8_t velocity, uint8_t channel) override {
		midi_matrix_manager->processNoteOff(this->get_source_id_for_channel(channel), note, velocity);
		if (this->all_source_id >= 0)
			midi_matrix_manager->processNoteOff(this->all_source_id, note, velocity);
	}

	bool already_initialised = false;
	virtual ParameterList* initialise_parameters() override {
		if (already_initialised && this->parameters != nullptr)
			return this->parameters;

		DeviceBehaviourUltimateBase::initialise_parameters();

		// The patterns own and save their parameters; this registers them with parameter_manager.
		for (unsigned int i = 0; i < sequencer->get_number_patterns(); ++i)
			sequencer->get_pattern(i)->getParameters(i);

		already_initialised = true;
		return this->parameters;
	}

	#ifdef ENABLE_SCREEN
		virtual MenuItemList* make_menu_items() override {
			MenuItemList* menuitems = DeviceBehaviourUltimateBase::make_menu_items();
			this->sequencer->make_menu_items(menu, 0, "Acid");
			this->output_processor->create_menu_items(true, "Acid outputs", "Acid");
			return menuitems;
		}

		virtual bool show_dedicated_parameters_page() {
			return false;
		}
	#endif

	virtual void setup_saveable_settings() override {
		DeviceBehaviourUltimateBase::setup_saveable_settings();
		register_child(this->sequencer);
		register_child(this->output_processor);
	}
};

extern VirtualBehaviour_Acid* behaviour_acid;

#endif
