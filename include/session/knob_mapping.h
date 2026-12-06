#pragma once

// How a 0-127 knob position maps to a control's value, with optional detents: a few knob positions
// around each detent all land exactly on its value, so points like "x1" or "no shuffle" are easy to
// hit, like the centre click of a pan pot. The rest of the range is spread over the other positions.
//
// Every value step and every detent has a key. A knob position and a value with the same key mean the
// ring already shows that value, so it needn't be moved (moving it would fight slow turns).
// A detent takes over the value step nearest to it, so that step is only reached through the detent.

#include <math.h>
#include <stdint.h>

struct KnobMapping {
	static constexpr uint8_t top = 127;
	static constexpr uint8_t max_detents = 2;
	static constexpr double detent_width = 6.0;		// knob positions per detent (one ring LED is about 8.5)
	static constexpr long minimum_steps_for_detents = 16;	// coarser controls already have wide steps

	double minimum = 0.0;
	double maximum = 1.0;
	double step = 0.0;
	double detents[max_detents] = {};
	uint8_t detent_count = 0;

	// Detents are values in the control's own units. Ones at (or next to) the ends of the range, or on
	// controls with only a few steps, are ignored.
	KnobMapping(
		double minimum,
		double maximum,
		double step,
		const double* detent_values = nullptr,
		uint8_t detent_values_count = 0
	) : minimum(minimum), maximum(maximum), step(step) {
		if (steps() < minimum_steps_for_detents)
			return;
		for (uint8_t index = 0; index < detent_values_count; ++index) {
			if (detent_count == max_detents)
				break;
			const long owned = lround(fraction(detent_values[index]) * steps());
			if (
				owned < 1
				|| owned > steps() - 1
			)
				continue;
			// keep them sorted, so zones are in knob order
			uint8_t position = detent_count;
			while (position > 0 && detents[position - 1] > detent_values[index]) {
				detents[position] = detents[position - 1];
				--position;
			}
			detents[position] = detent_values[index];
			++detent_count;
		}
	}

	// Number of value steps across the range (the values are step 0 to step N).
	long steps() const {
		if (!(step > 0.0) || !(maximum > minimum))
			return 0;
		return lround((maximum - minimum) / step);
	}

	long key_for_knob(uint8_t knob) const {
		const long count = steps();
		if (count <= 0)
			return 0;
		double knob_position = knob;
		if (knob_position > top)
			knob_position = top;
		double zones_before = 0.0;
		for (uint8_t index = 0; index < detent_count; ++index) {
			const double start = detent_start(index);
			if (
				knob_position >= start
				&& knob_position <= start + detent_width
			)
				return detent_key(index);
			if (knob_position > start + detent_width)
				zones_before += detent_width;
		}
		double position_fraction = (knob_position - zones_before) / free_span();
		if (position_fraction < 0.0)
			position_fraction = 0.0;
		else if (position_fraction > 1.0)
			position_fraction = 1.0;
		long index = static_cast<long>(floor(position_fraction * count + 0.5));
		// the step a detent owns is only reached through the detent: step past it, away from the detent
		for (uint8_t detent = 0; detent < detent_count; ++detent) {
			if (index != owned_step(detent))
				continue;
			if (position_fraction < fraction(detents[detent]))
				--index;
			else
				++index;
		}
		return clamp_step(index);
	}

	long key_for_value(double value) const {
		const long count = steps();
		if (count <= 0)
			return 0;
		const long index = clamp_step(static_cast<long>(floor(fraction(value) * count + 0.5)));
		for (uint8_t detent = 0; detent < detent_count; ++detent) {
			if (index == owned_step(detent))
				return detent_key(detent);
		}
		return index;
	}

	double value_for_key(long key) const {
		if (key < 0) {
			const long detent = -key - 1;
			if (detent < detent_count)
				return detents[detent];
			return minimum;
		}
		if (key >= steps())
			return maximum;
		return minimum + key * step;
	}

	uint8_t knob_for_key(long key) const {
		const long count = steps();
		if (count <= 0)
			return 0;
		double knob_position = 0.0;
		if (key < 0) {
			const long detent = -key - 1;
			if (detent >= detent_count)
				return 0;
			knob_position = detent_start(static_cast<uint8_t>(detent)) + detent_width / 2.0;
		} else {
			const double key_fraction = static_cast<double>(clamp_step(key)) / count;
			knob_position = key_fraction * free_span();
			for (uint8_t detent = 0; detent < detent_count; ++detent) {
				if (fraction(detents[detent]) < key_fraction)
					knob_position += detent_width;
			}
		}
		knob_position = floor(knob_position + 0.5);
		if (knob_position < 0.0)
			return 0;
		if (knob_position > top)
			return top;
		return static_cast<uint8_t>(knob_position);
	}

	double value_for_knob(uint8_t knob) const { return value_for_key(key_for_knob(knob)); }
	uint8_t knob_for_value(double value) const { return knob_for_key(key_for_value(value)); }

private:
	double fraction(double value) const {
		if (!(maximum > minimum))
			return 0.0;
		const double result = (value - minimum) / (maximum - minimum);
		if (result < 0.0)
			return 0.0;
		if (result > 1.0)
			return 1.0;
		return result;
	}

	// knob positions left for the ordinary steps once the detent zones are taken out
	double free_span() const { return top - detent_count * detent_width; }

	// where detent `index`'s zone starts on the knob
	double detent_start(uint8_t index) const {
		return fraction(detents[index]) * free_span() + index * detent_width;
	}

	long owned_step(uint8_t index) const { return lround(fraction(detents[index]) * steps()); }

	static long detent_key(uint8_t index) { return -static_cast<long>(index) - 1; }

	long clamp_step(long index) const {
		if (index < 0)
			return 0;
		const long count = steps();
		if (index > count)
			return count;
		return index;
	}
};
