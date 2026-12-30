#pragma once

// What EucDrums and FlexiArp share: a Euclidean sequencer driving an output processor, with Session lane
// lock and device-knob pages ("Groups", then two patterns per page; see docs/session-knobs.md).
//
// A subclass makes its output processor and adds its nodes, sets its menu names, then calls
// setup_sequencer(). It keeps its own label, outputs and note routing.
// Saved settings are the same as before the split: the sequencer, then the output processor.

#include <Arduino.h>
#include "Config.h"

#if defined(ENABLE_EUCLIDIAN) || defined(ENABLE_FLEXIARP)

#include "behaviours/behaviour_base.h"

#include "sequencer/Euclidian.h"
#include "outputs/output_processor.h"

#include "session/lane_lock.h"
#include "session/lane_knobs.h"
#include "session/parameter_knob.h"

class VirtualBehaviour_EuclidianBase : virtual public DeviceBehaviourUltimateBase {
protected:
	EuclidianSequencer* sequencer = nullptr;
	MIDIOutputProcessor* output_processor = nullptr;

	#ifdef ENABLE_SCREEN
		// For the menus; each subclass sets its own.
		const char* menu_group_name = "Euclidian";
		const char* outputs_menu_title = "Outputs";
		int menu_combine_pages = Euclidian::CombinePageOption::COMBINE_LOCKS_WITH_CIRCLE
			| Euclidian::CombinePageOption::COMBINE_MODULATION_WITH_MUTATION
			| Euclidian::CombinePageOption::COMBINE_PATTERN_MODULATION_WITH_PATTERN;
	#endif

	// Call from the subclass constructor, once output_processor and its nodes exist.
	void setup_sequencer(const char* pattern_label_prefix, uint8_t pattern_count) {
		this->sequencer = new EuclidianSequencer(
			this->output_processor->get_available_outputs(),
			pattern_label_prefix,
			pattern_count
		);
		this->output_processor->configure_sequencer(this->sequencer);
		this->sequencer->initialise_patterns();
		this->sequencer->reset_patterns();
		this->output_processor->setup_parameters();
	}

public:
	virtual int getType() override {
		return BehaviourType::virt;
	}

	virtual void on_tick(uint32_t ticks) override {
		if (this->sequencer->is_running())
			this->sequencer->on_tick(ticks);
		if (this->output_processor->is_enabled())
			this->output_processor->process();
	}

	virtual void loop(uint32_t ticks) override {
		this->restore_saved_lock();
		this->output_processor->loop();
		this->sequencer->on_loop(ticks);
	}

	virtual void release_outputs() override {
		this->sequencer->release_outputs();
	}

	uint8_t get_lock_target_count() const {
		if (this->sequencer == nullptr)
			return 0;
		return this->sequencer->get_number_patterns();
	}

	SimplePattern* get_lock_target(uint8_t index) {
		if (index >= this->get_lock_target_count())
			return nullptr;
		return this->sequencer->get_pattern(index);
	}

	EuclidianPattern* get_pattern(uint8_t index) {
		return static_cast<EuclidianPattern*>(this->get_lock_target(index));
	}

	void set_all_patterns_locked(bool locked) {
		for (uint8_t i = 0; i < this->get_lock_target_count(); ++i)
			this->sequencer->get_pattern(i)->set_locked(locked);
	}

	// Session lane lock: lock = seed lock (keeps the variation), freeze = every pattern locked
	virtual bool supports_lane_lock() override { return true; }
	virtual bool supports_lane_lock_without_freeze() override { return true; }
	virtual LaneLock get_lane_lock() override { return lane_lock_get(this->sequencer); }
	virtual void set_lane_lock(LaneLock lock) override { lane_lock_set(this->sequencer, lock); }

	// Session clips: a clip holds the settings and the variation (the "Variation" setting below).
	// The lane is unlocked while a clip is applied, so it's heard; then the clip's variation is
	// replayed and the lock put back, keeping a locked or frozen lane on the clip's variation.
	// An unlocked lane mutates on from it at the next phrase.
	LaneLock lock_before_clip = LaneLock::Unlocked;
	uint32_t variation_before_clip = 0;
	bool clip_variation_pending = false;
	uint32_t clip_variation = 0;

	virtual void begin_clip_launch() override {
		this->lock_before_clip = this->get_lane_lock();
		this->variation_before_clip = this->sequencer->get_seed_phrase();
		this->clip_variation_pending = false;
		if (this->lock_before_clip != LaneLock::Unlocked)
			this->set_lane_lock(LaneLock::Unlocked);
	}

	// Session lane lock, saved with the project ("Lane lock" and "Locked variation" below; the
	// patterns' own lock flags are only saved in scenes). Loading sets the seed lock at once, so
	// anything that reads the variation straight after (row 1's starting state) gets it; the lock is
	// put back from loop(), once the whole project has loaded.
	int saved_lock_variation = -1;
	LaneLock saved_lane_lock = LaneLock::Unlocked;
	bool saved_lock_pending = false;

	// As a clip launch does: replay the variation with the patterns unlocked, then lock them back on it.
	void restore_saved_lock() {
		if (!this->saved_lock_pending)
			return;
		this->saved_lock_pending = false;
		if (this->saved_lane_lock == LaneLock::Unlocked) {
			this->set_lane_lock(LaneLock::Unlocked);
			return;
		}
		this->set_lane_lock(LaneLock::Unlocked);
		if (this->saved_lock_variation >= 0)
			this->sequencer->apply_variation(static_cast<uint32_t>(this->saved_lock_variation));
		this->sequencer->do_deferred_recomputes();
		this->set_lane_lock(this->saved_lane_lock);
		if (this->saved_lock_variation >= 0)
			this->sequencer->set_locked_seed(static_cast<uint32_t>(this->saved_lock_variation));
	}

	virtual void end_clip_launch() override {
		uint32_t variation = this->variation_before_clip;
		if (this->clip_variation_pending) {
			variation = this->clip_variation;
			this->sequencer->apply_variation(variation);
			// row 1 launched by a project load, before loop() puts the saved lock back: the clip's
			// variation wins, so that's the one the lane locks on
			if (this->saved_lock_pending)
				this->saved_lock_variation = static_cast<int>(variation);
		}
		this->clip_variation_pending = false;
		this->sequencer->do_deferred_recomputes();
		if (this->lock_before_clip == LaneLock::Unlocked)
			return;
		this->set_lane_lock(this->lock_before_clip);
		this->sequencer->set_locked_seed(variation);
	}

	#ifdef ENABLE_PARAMETERS
		// Session device-knob pages: "Groups" first, then two patterns per page.
		static constexpr uint8_t density_knob_count = 4;
		static constexpr uint8_t shuffle_knob_count = 2;

		virtual uint8_t get_lane_knob_page_count() override {
			uint8_t pattern_pages = (this->get_lock_target_count() + 1) / 2;
			if (pattern_pages > LaneKnobPage::max_pages - 1)
				pattern_pages = LaneKnobPage::max_pages - 1;
			return 1 + pattern_pages;
		}

		virtual bool get_lane_knob_page(uint8_t index, LaneKnobPage& page) override {
			if (index >= this->get_lane_knob_page_count())
				return false;
			page = LaneKnobPage();
			if (index == 0)
				return this->get_groups_page(page);
			return this->get_patterns_page(index, page);
		}

		#ifdef ENABLE_SCREEN
			// "Groups": the page with the densities; a pattern page: each of its two patterns' pages
			virtual uint8_t get_lane_knob_menu_pages(uint8_t index, page_t** pages, uint8_t capacity) override {
				uint8_t count = 0;
				if (index == 0) {
					if (
						capacity > 0
						&& this->sequencer->densities_menu_page != nullptr
					)
						pages[count++] = this->sequencer->densities_menu_page;
					return count;
				}
				for (uint8_t half = 0; half < 2 && count < capacity; ++half) {
					EuclidianPattern* pattern = this->get_pattern((index - 1) * 2 + half);
					if (
						pattern != nullptr
						&& pattern->menu_page != nullptr
					)
						pages[count++] = pattern->menu_page;
				}
				return count;
			}
		#endif
	#endif

	bool already_initialised = false;

	// Adds the sequencer's parameters to this behaviour's, so they are saved and can be modulated.
	virtual ParameterList* initialise_parameters() override {
		Serial_printf("%s#initialise_parameters()...", this->get_label());
		if (
			this->already_initialised
			&& this->parameters != nullptr
		)
			return this->parameters;

		DeviceBehaviourUltimateBase::initialise_parameters();

		ParameterList* sequencer_parameters = this->sequencer->getParameters();
		if (sequencer_parameters != nullptr) {
			for (auto* parameter : *sequencer_parameters)
				this->parameters->add(parameter);
		}

		// already done in setup_sequencer(); the parameter manager skips ones it already has
		this->output_processor->setup_parameters();

		this->already_initialised = true;
		return this->parameters;
	}

	#ifdef ENABLE_SCREEN
		virtual MenuItemList* make_menu_items() override {
			MenuItemList* menuitems = DeviceBehaviourUltimateBase::make_menu_items();

			menuitems->add(new LambdaActionItem("Lock all Euclidean patterns", [this]() {
				this->set_all_patterns_locked(true);
			}));
			menuitems->add(new LambdaActionItem("Unlock all Euclidean patterns", [this]() {
				this->set_all_patterns_locked(false);
			}));

			this->sequencer->make_menu_items(menu, this->menu_combine_pages, this->menu_group_name);
			this->output_processor->create_menu_items(true, this->outputs_menu_title, this->menu_group_name);

			return menuitems;
		}

		virtual bool show_dedicated_parameters_page() {
			return false;
		}
	#endif

	virtual void setup_saveable_settings() override {
		DeviceBehaviourUltimateBase::setup_saveable_settings();
		// the sequencer and output processor are children; sl_setup_all calls their setup_saveable_settings()
		register_child(this->sequencer);
		register_child(this->output_processor);
		// the variation, for Session clips only: snapshot scope, so it isn't saved with projects
		register_setting(
			new LSaveableSetting<uint32_t>(
				"Variation",
				"Session clip",
				nullptr,
				[this](uint32_t variation) {
					this->clip_variation = variation;
					this->clip_variation_pending = true;
				},
				[this]() -> uint32_t { return this->sequencer->get_seed_phrase(); }
			),
			SL_SCOPE_CLIP
		);
		// the lane lock and its variation, project scope only: clips and scenes never change the lock.
		// Lane lock: a LaneLock. Locked variation: -1 = not seed-locked.
		register_setting(
			new LSaveableSetting<int>(
				"Lane lock",
				"Session lane lock",
				nullptr,
				[this](int lock) {
					if (
						lock < static_cast<int>(LaneLock::Unlocked)
						|| lock > static_cast<int>(LaneLock::Locked)
					)
						lock = static_cast<int>(LaneLock::Unlocked);
					this->saved_lane_lock = static_cast<LaneLock>(lock);
					this->saved_lock_pending = true;
				},
				[this]() -> int { return static_cast<int>(this->get_lane_lock()); }
			),
			SL_SCOPE_PROJECT
		);
		register_setting(
			new LSaveableSetting<int>(
				"Locked variation",
				"Session lane lock",
				nullptr,
				[this](int variation) {
					this->saved_lock_variation = variation;
					if (variation < 0) {
						this->sequencer->set_euclidian_seed_lock(false);
						return;
					}
					this->sequencer->set_euclidian_seed_lock(true);
					this->sequencer->set_locked_seed(static_cast<uint32_t>(variation));
				},
				[this]() -> int {
					if (!this->sequencer->is_euclidian_seed_lock())
						return -1;
					return static_cast<int>(this->sequencer->get_seed_phrase());
				}
			),
			SL_SCOPE_PROJECT
		);
	}

	#ifdef ENABLE_PARAMETERS
	protected:	// FlexiArp reuses the Groups page
		ScaledParameterKnob* lane_density_knobs[density_knob_count] = {};
		ParameterKnob* lane_master_density_knob = nullptr;
		ParameterKnob* lane_mutation_knob = nullptr;
		ParameterKnob* lane_shuffle_knobs[shuffle_knob_count] = {};
		bool lane_knobs_built = false;
		char pattern_page_names[LaneKnobPage::max_pages][24] = {};

		// Parameters exist once setup is done, so the knobs are made on first use.
		void build_lane_knobs() {
			if (this->lane_knobs_built)
				return;
			this->lane_knobs_built = true;

			static const char* const density_labels[density_knob_count] = {"Density 1", "Density 2", "Density 3", "Density 4"};
			ParameterList* parameters = this->get_parameters();
			for (uint8_t group = 0; group < density_knob_count; ++group) {
				char label[24];
				snprintf(label, sizeof(label), "Global density %u", static_cast<unsigned>(group));
				FloatParameter* density = find_parameter(parameters, label);
				if (density == nullptr)
					continue;
				// the density knobs show and set what you hear: the group times the master density
				this->lane_density_knobs[group] = new ScaledParameterKnob(
					density,
					density_labels[group],
					this->get_label(),
					[](void* context) -> float {
						return static_cast<EuclidianSequencer*>(context)->get_master_density_factor();
					},
					this->sequencer
				);
			}

			// multiplies all four groups, keeping their proportions: centre = as set, left = x0, right = x1.5
			FloatParameter* master_density = find_parameter(parameters, "Master density");
			if (master_density != nullptr) {
				this->lane_master_density_knob = new ParameterKnob(master_density, "Master density", this->get_label());
				this->lane_master_density_knob->formatter = [](float normal, char* buffer, size_t capacity) {
					snprintf(buffer, capacity, "x%.2f", euclidian_master_density_factor(normal));
				};
			}

			FloatParameter* mutation = find_parameter(parameters, "Mutation amount");
			if (mutation != nullptr) {
				// a whole number (0-8), so one knob step per value
				this->lane_mutation_knob = new ParameterKnob(
					mutation,
					"Mutation amount",
					this->get_label(),
					1.0 / (MAXIMUM_MUTATION_COUNT - MINIMUM_MUTATION_COUNT)
				);
			}

			#ifdef ENABLE_SHUFFLE
				for (uint8_t track = 0; track < shuffle_knob_count; ++track)
					this->lane_shuffle_knobs[track] = make_shuffle_amount_knob(track, this->get_label());
			#endif
		}

		// top row: the 4 density groups; bottom row: master density, mutation, shuffle 0 and 1
		bool get_groups_page(LaneKnobPage& page) {
			this->build_lane_knobs();
			page.name = "Groups";

			static const char* const density_short_labels[density_knob_count] = {"Den1", "Den2", "Den3", "Den4"};
			for (uint8_t group = 0; group < density_knob_count; ++group) {
				ScaledParameterKnob* density = this->lane_density_knobs[group];
				if (density == nullptr)
					continue;
				page.knobs[group] = LaneKnob(density, density, density_short_labels[group]);
				page.knobs[group].hold_source = density;	// held while master is at x0
				// detent where the patterns play their pulses as written (the default density)
				page.knobs[group].add_detent(DEFAULT_DENSITY / MAXIMUM_DENSITY);
			}

			if (this->lane_master_density_knob != nullptr) {
				page.knobs[4] = LaneKnob(this->lane_master_density_knob, this->lane_master_density_knob, "Mast", true);
				page.knobs[4].add_detent(0.5);		// x1: the groups as set
			}

			if (this->lane_mutation_knob != nullptr)
				page.knobs[5] = LaneKnob(this->lane_mutation_knob, this->lane_mutation_knob, "Mut");

			#ifdef ENABLE_SHUFFLE
				static const char* const shuffle_short_labels[shuffle_knob_count] = {"Shf0", "Shf1"};
				for (uint8_t track = 0; track < shuffle_knob_count; ++track) {
					page.knobs[6 + track] = shuffle_amount_lane_knob(
						this->lane_shuffle_knobs[track],
						shuffle_short_labels[track]
					);
				}
			#endif
			return true;
		}

		// two patterns per page: the top row edits the first, the bottom row the second
		bool get_patterns_page(uint8_t index, LaneKnobPage& page) {
			static const char* const pattern_short_labels[4] = {"Stps", "Puls", "Rot", "Dur"};
			const uint8_t first_pattern = (index - 1) * 2;
			const char* pattern_names[2] = {"-", "-"};
			for (uint8_t half = 0; half < 2; ++half) {
				EuclidianPattern* pattern = this->get_pattern(first_pattern + half);
				if (pattern == nullptr)
					continue;
				if (pattern->get_output_label() != nullptr)
					pattern_names[half] = pattern->get_output_label();
				for (uint8_t control = 0; control < 4; ++control) {
					page.knobs[half * 4 + control] = LaneKnob(
						pattern,
						pattern->get_direct_control(control),
						pattern_short_labels[control]
					);
					#ifdef ENABLE_SCREEN
						// flash in the pattern's colour, as in its menu pages
						page.knobs[half * 4 + control].set_colour(pattern->get_colour());
					#endif
				}
			}
			snprintf(
				this->pattern_page_names[index],
				sizeof(this->pattern_page_names[index]),
				"%.10s/%.10s",
				pattern_names[0],
				pattern_names[1]
			);
			page.name = this->pattern_page_names[index];
			return true;
		}
	#endif
};

#endif
