// The page around a program built for the browser with kipple-replicant: screen, controls, sound
// and MIDI. web/README.md says how to use it.

'use strict';

// What the page shows comes from page-config.js, loaded first, which sets window.KIPPLE_PAGE:
//   title, subtitle, footer_html   the page's header and footer
//   usb_devices   [{ name, match (a RegExp for the Web MIDI port's name), vendor, product }]: the
//                 USB MIDI devices a program with kipple_usb_plug can have plugged in
//   examples      { key: { title, description, screen, pot, pot_start, voices, source, source_link } }
//                 voices: { channel (from 1): [role, name, start level] } for the built-in synth
//                 source: a file next to the page to show in "Show the code"; source_link: a URL
//   default       the key shown when the address doesn't name one
const PAGE = window.KIPPLE_PAGE || {};
const EXAMPLES = PAGE.examples || {};

const MAX_DELAY_MS = 100;    // never schedule further ahead than this (the clock runs 30 ms ahead)
const DRUM_CHANNEL = 9;      // MIDI channel 10

const params = new URLSearchParams(location.search);
let name = params.get('example');
if (!EXAMPLES[name])
	name = PAGE.default || Object.keys(EXAMPLES)[0];
const example = EXAMPLES[name];

let kipple = null;           // the Emscripten module, once loaded
let output = null;           // the main choice: a Web MIDI output, or null for the built-in synth

// ─── page setup ──────────────────────────────────────────────────────────────

const $ = (id) => document.getElementById(id);

if (PAGE.title) {
	document.title = PAGE.title;
	$('page-title').textContent = PAGE.title;
}
if (PAGE.subtitle)
	$('page-subtitle').textContent = PAGE.subtitle;
if (PAGE.footer_html)
	$('page-footer').innerHTML = PAGE.footer_html;
$('examples').hidden = Object.keys(EXAMPLES).length < 2;
for (const [key, info] of Object.entries(EXAMPLES)) {
	const link = document.createElement('a');
	link.href = '?example=' + key;
	link.textContent = info.title;
	if (key === name)
		link.className = 'current';
	$('examples').append(link);
}
$('title').textContent = example.title;
$('description').textContent = example.description;
$('screen').hidden = !example.screen;
$('controls').hidden = !example.screen;
$('keys').hidden = !example.screen;
$('no-screen').hidden = !!example.screen;
$('pot-box').hidden = !example.pot;
$('source-link').hidden = !example.source_link;
$('source-link').href = example.source_link || '';
$('source-box').hidden = !example.source;

// The build copies the source next to the page, so this shows exactly what's running.
$('source-box').addEventListener('toggle', async () => {
	if (!$('source-box').open || $('source').dataset.loaded)
		return;
	try {
		const response = await fetch(example.source);
		if (!response.ok)
			throw new Error(response.status);
		$('source').textContent = await response.text();
		$('source').dataset.loaded = '1';
	}
	catch (error) {
		$('source').textContent = "Couldn't load the source.";
	}
});

// ─── notes log ───────────────────────────────────────────────────────────────

const NOTE_NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
const log_lines = [];

function log_note(channel, note, velocity) {
	const label = NOTE_NAMES[note % 12] + (Math.floor(note / 12) - 1);
	log_lines.unshift(`ch${String(channel + 1).padEnd(3)} ${label.padEnd(4)} vel ${velocity}`);
	log_lines.length = Math.min(log_lines.length, 14);
}

setInterval(() => { $('log').textContent = log_lines.join('\n'); }, 100);

// ─── built-in synth ──────────────────────────────────────────────────────────
// Each MIDI channel gets a voice by its role (each example's `voices`, channels counted from 1):
//   acid   a 303-ish bass: a sawtooth through a resonant filter that each note sweeps. Accents
//          (velocity 100 and up) sweep harder and play louder; a note that starts just as the last
//          one ends slides to it instead of starting again.
//   pad    chords: two detuned saws, soft attack
//   pluck  arps: a short filtered square, with some delay
//   lead   melodies: a filtered saw, with some delay
//   bell   a two-operator FM bell
// Channel 10 is drums, roughly a 909 with 808-ish metal for the hats and cymbals.
// Each channel has a bus with its level (the Mix knobs) and its send to the delay. The Synth knobs
// set the acid voice, the drive and the delay.

const SYNTH_DEFAULTS = {
	cutoff: 0.22,      // where the acid filter rests
	resonance: 0.72,
	env_mod: 0.62,     // how far each note opens it
	decay: 0.35,       // how fast it closes
	accent: 0.6,
	drive: 0.45,
	delay: 0.3,
};
const SYNTH_KEY = 'kipple-synth';
const synth = Object.assign({}, SYNTH_DEFAULTS);
try {
	Object.assign(synth, JSON.parse(localStorage.getItem(SYNTH_KEY) || '{}'));
} catch (error) {
	// no storage: the defaults
}

const DELAY_SECONDS = 0.36;     // a dotted eighth at 125 BPM

let audio = null;
let mix = null;            // every voice goes here, then drive, then a compressor
let drive = null;
let delay_send = null;     // voices send some of themselves here for the delay
let delay_feedback = null;
let noise = null;
const voices = new Map();        // "channel:note" -> { release(when) }: pads, plucks, leads
const acid_voices = new Map();   // channel -> the one acid voice on it

function midi_to_hz(note) {
	return 440 * Math.pow(2, (note - 69) / 12);
}

function voice_role(channel) {
	if (channel === DRUM_CHANNEL)
		return 'drums';
	if (example.voices && example.voices[channel + 1])
		return example.voices[channel + 1][0];
	return 'lead';
}

// ─── each channel's bus: its level, and its send to the delay

const DELAY_SEND = { acid: 0.25, pad: 0.25, pluck: 0.9, lead: 0.7, bell: 0.6, drums: 0 };
const MIX_KEY = 'kipple-mix-' + name;
const mix_levels = {};      // channel (from 0) -> 0..1, as the knob was set; 0.8 is as it comes
try {
	Object.assign(mix_levels, JSON.parse(localStorage.getItem(MIX_KEY) || '{}'));
} catch (error) {
	// no storage: as they come
}
const buses = new Map();    // channel -> { level, send }

// Where a part's Mix knob starts: [role, name, level] in example.voices, or 0.8.
function default_mix_level(channel) {
	const voice = example.voices && example.voices[channel + 1];
	if (voice && voice.length > 2)
		return voice[2];
	return 0.8;
}

function mix_level(channel) {
	if (channel in mix_levels)
		return mix_levels[channel];
	return default_mix_level(channel);
}

function bus_gain(channel) {
	return Math.pow(mix_level(channel) / 0.8, 2);
}

function bus(channel) {
	if (buses.has(channel))
		return buses.get(channel).level;
	const level = audio.createGain();
	level.gain.value = bus_gain(channel);
	level.connect(mix);
	const send = audio.createGain();
	send.gain.value = (DELAY_SEND[voice_role(channel)] || 0) * synth.delay;
	level.connect(send).connect(delay_send);
	buses.set(channel, { level, send });
	return level;
}

function set_mix_level(channel, value) {
	mix_levels[channel] = value;
	if (buses.has(channel))
		buses.get(channel).level.gain.value = bus_gain(channel);
	try {
		localStorage.setItem(MIX_KEY, JSON.stringify(mix_levels));
	} catch (error) {
		// no storage: it just won't be remembered
	}
}

function drive_curve(amount) {
	const k = 1 + amount * 18;
	const curve = new Float32Array(1024);
	for (let i = 0; i < curve.length; i++) {
		const x = i / (curve.length - 1) * 2 - 1;
		curve[i] = Math.tanh(k * x) / Math.tanh(k);
	}
	return curve;
}

function start_audio() {
	if (audio)
		return;
	audio = new AudioContext();
	const compressor = audio.createDynamicsCompressor();
	compressor.threshold.value = -14;
	compressor.ratio.value = 4;
	compressor.connect(audio.destination);
	drive = audio.createWaveShaper();
	drive.oversample = '2x';
	drive.connect(compressor);
	mix = audio.createGain();
	mix.connect(drive);
	update_drive();

	// a feedback delay, darkened each time round
	delay_send = audio.createGain();
	const delay = audio.createDelay(1.0);
	delay.delayTime.value = DELAY_SECONDS;
	delay_feedback = audio.createGain();
	const darken = audio.createBiquadFilter();
	darken.type = 'lowpass';
	darken.frequency.value = 2800;
	delay_send.connect(delay);
	delay.connect(darken).connect(delay_feedback).connect(delay);
	darken.connect(mix);
	update_delay();

	noise = audio.createBuffer(1, audio.sampleRate, audio.sampleRate);
	const samples = noise.getChannelData(0);
	for (let i = 0; i < samples.length; i++)
		samples[i] = Math.random() * 2 - 1;
}

function update_drive() {
	if (!audio)
		return;
	drive.curve = drive_curve(synth.drive);
	// keep busy passages under 1 going in: past that the drive's curve is a hard edge
	mix.gain.value = 0.45 - synth.drive * 0.12;
}

function update_delay() {
	if (!audio)
		return;
	delay_feedback.gain.value = 0.25 + synth.delay * 0.4;
	for (const [channel, channel_bus] of buses)
		channel_bus.send.gain.value = (DELAY_SEND[voice_role(channel)] || 0) * synth.delay;
}

// ─── drums

let drum_out = null;     // the drum channel's bus, while a drum plays

function decay_envelope(gain, when, level, decay) {
	gain.gain.setValueAtTime(0.0001, when);
	gain.gain.exponentialRampToValueAtTime(level, when + 0.002);
	gain.gain.exponentialRampToValueAtTime(0.0001, when + decay);
}

function play_noise(when, level, decay, filter_type, frequency, q = 0.8) {
	const source = audio.createBufferSource();
	source.buffer = noise;
	source.playbackRate.value = 0.8 + Math.random() * 0.4;
	const filter = audio.createBiquadFilter();
	filter.type = filter_type;
	filter.frequency.value = frequency;
	filter.Q.value = q;
	const gain = audio.createGain();
	decay_envelope(gain, when, level, decay);
	source.connect(filter).connect(gain).connect(drum_out);
	source.start(when, Math.random() * 0.5);
	source.stop(when + decay + 0.05);
	return gain;
}

function play_tone(when, level, decay, from_hz, to_hz, sweep, type = 'sine') {
	const osc = audio.createOscillator();
	osc.type = type;
	osc.frequency.setValueAtTime(from_hz, when);
	osc.frequency.exponentialRampToValueAtTime(to_hz, when + sweep);
	const gain = audio.createGain();
	decay_envelope(gain, when, level, decay);
	osc.connect(gain).connect(drum_out);
	osc.start(when);
	osc.stop(when + decay + 0.05);
}

// The 808's six square waves, for hats, cymbals and cowbell.
const METAL_HZ = [205.3, 304.4, 369.6, 522.7, 540.0, 800.0];

function play_metal(when, level, decay, highpass_hz, frequencies = METAL_HZ) {
	const bandpass = audio.createBiquadFilter();
	bandpass.type = 'bandpass';
	bandpass.frequency.value = 10000;
	bandpass.Q.value = 0.6;
	const highpass = audio.createBiquadFilter();
	highpass.type = 'highpass';
	highpass.frequency.value = highpass_hz;
	const gain = audio.createGain();
	decay_envelope(gain, when, level, decay);
	bandpass.connect(highpass).connect(gain).connect(drum_out);
	for (const hz of frequencies) {
		const osc = audio.createOscillator();
		osc.type = 'square';
		osc.frequency.value = hz * 1.37;
		osc.connect(bandpass);
		osc.start(when);
		osc.stop(when + decay + 0.05);
	}
	return gain;
}

// General MIDI drum notes.
function play_drum(note, velocity, when) {
	drum_out = bus(DRUM_CHANNEL);
	const level = 0.25 + 0.75 * velocity / 127;
	switch (note) {
		case 35:
		case 36:     // kick: a sine falling fast, with a click
			play_tone(when, level * 0.95, 0.45, 190, 46, 0.09);
			play_noise(when, level * 0.25, 0.012, 'bandpass', 3200, 1.2);
			return;
		case 37:     // side stick
			play_tone(when, level * 0.35, 0.04, 1700, 1500, 0.02, 'triangle');
			play_noise(when, level * 0.2, 0.025, 'bandpass', 2500, 2);
			return;
		case 38:
		case 40:     // snare: a tuned body and bright noise
			play_tone(when, level * 0.4, 0.11, 240, 180, 0.05, 'triangle');
			play_noise(when, level * 0.5, 0.22, 'highpass', 1400);
			return;
		case 39: {   // clap: three quick bursts and a tail
			for (const offset of [0, 0.011, 0.022])
				play_noise(when + offset, level * 0.45, 0.012, 'bandpass', 1150, 1.4);
			play_noise(when + 0.03, level * 0.4, 0.2, 'bandpass', 1150, 1.4);
			return;
		}
		case 42:
		case 44:     // closed and pedal hat
			play_metal(when, level * 0.22, note === 42 ? 0.045 : 0.07, 7000);
			return;
		case 46:     // open hat
			play_metal(when, level * 0.2, 0.32, 7000);
			return;
		case 49:
		case 52:
		case 55:
		case 57:     // crash, china, splash
			play_metal(when, level * 0.13, note === 55 ? 0.5 : 1.1, 5000);
			play_noise(when, level * 0.08, 0.9, 'highpass', 6000);
			return;
		case 51:
		case 59:     // ride
			play_metal(when, level * 0.1, 0.7, 3500);
			return;
		case 53:     // ride bell
			play_metal(when, level * 0.14, 0.5, 1500, [540, 800, 1250]);
			return;
		case 54:     // tambourine
			play_noise(when, level * 0.13, 0.12, 'highpass', 8000);
			play_metal(when, level * 0.05, 0.1, 6000);
			return;
		case 56:     // cowbell
			play_metal(when, level * 0.2, 0.25, 500, [540, 800]);
			return;
		case 58: {   // vibraslap: a rattle
			for (let i = 0; i < 6; i++)
				play_noise(when + i * 0.03, level * 0.11 * (1 - i / 7), 0.025, 'bandpass', 2600, 3);
			return;
		}
	}
	if (note >= 41 && note <= 50) {     // toms, low to high
		const hz = 80 + (note - 41) * 22;
		play_tone(when, level * 0.42, 0.26, hz * 1.6, hz, 0.12);
		return;
	}
	play_noise(when, level * 0.2, 0.03, 'bandpass', 300 + note * 40);
}

// ─── acid

function acid_cutoff_hz() {
	return 60 * Math.pow(2, synth.cutoff * 7.5);      // 60 Hz .. about 11 kHz
}

function acid_note_on(channel, note, velocity, when) {
	const accent = velocity >= 100;
	const frequency = midi_to_hz(note);
	const level = 0.28 * (0.6 + 0.4 * velocity / 127) * (accent ? 1 + synth.accent * 0.6 : 1);
	const previous = acid_voices.get(channel);

	// a slide: this note starts as the last one stops, so carry on from it
	if (
		previous
		&& previous.released_at !== null
		&& Math.abs(when - previous.released_at) < 0.004
	) {
		previous.osc.frequency.cancelScheduledValues(when);
		previous.osc.frequency.setTargetAtTime(frequency, when, 0.022);
		previous.amp.gain.cancelScheduledValues(previous.released_at);
		previous.amp.gain.setTargetAtTime(level * 0.8, when, 0.01);
		previous.osc.stop(when + 60);      // the last stop() wins: keep it going
		previous.note = note;
		previous.released_at = null;
		return;
	}
	if (previous)
		previous.amp.gain.setTargetAtTime(0.0001, when, 0.004);

	const osc = audio.createOscillator();
	osc.type = 'sawtooth';
	osc.frequency.setValueAtTime(frequency, when);
	const filter = audio.createBiquadFilter();
	filter.type = 'lowpass';
	filter.Q.value = 1 + synth.resonance * 22;
	const resting = acid_cutoff_hz();
	const sweep = synth.env_mod * (accent ? 1 + synth.accent : 1);
	const peak = Math.min(resting * Math.pow(2, 1 + sweep * 5), 16000);
	const closing = (0.03 + synth.decay * 0.35) * (accent ? 0.6 : 1);
	filter.frequency.setValueAtTime(peak, when);
	filter.frequency.setTargetAtTime(resting, when + 0.002, closing);
	const amp = audio.createGain();
	amp.gain.setValueAtTime(0.0001, when);
	amp.gain.exponentialRampToValueAtTime(level, when + 0.003);
	amp.gain.setTargetAtTime(level * 0.8, when + 0.003, 0.25);
	osc.connect(filter).connect(amp).connect(bus(channel));
	osc.start(when);
	osc.stop(when + 60);
	acid_voices.set(channel, { osc, amp, note, released_at: null });
}

function acid_note_off(channel, note, when) {
	const voice = acid_voices.get(channel);
	if (
		!voice
		|| voice.note !== note
		|| voice.released_at !== null
	)
		return;
	voice.amp.gain.cancelScheduledValues(when);
	voice.amp.gain.setTargetAtTime(0.0001, when, 0.012);
	voice.osc.stop(when + 0.2);
	voice.released_at = when;
}

// ─── pads, plucks and leads

function poly_note_on(role, channel, note, velocity, when) {
	poly_note_off(channel, note, when);
	const frequency = midi_to_hz(note);
	const amp = audio.createGain();
	const filter = audio.createBiquadFilter();
	filter.type = 'lowpass';
	const oscillators = [];
	const add_osc = (type, detune_cents) => {
		const osc = audio.createOscillator();
		osc.type = type;
		osc.frequency.value = frequency;
		osc.detune.value = detune_cents;
		osc.connect(filter);
		osc.start(when);
		oscillators.push(osc);
	};
	let level = 0.05 + 0.05 * velocity / 127;
	let release_seconds = 0.08;
	amp.gain.setValueAtTime(0.0001, when);
	if (role === 'pad') {
		add_osc('sawtooth', -9);
		add_osc('sawtooth', 9);
		filter.frequency.value = 1300;
		filter.Q.value = 0.8;
		level *= 0.55;
		amp.gain.linearRampToValueAtTime(level, when + 0.06);
		release_seconds = 0.25;
	}
	else if (role === 'pluck') {
		add_osc('square', 0);
		filter.Q.value = 6;
		filter.frequency.setValueAtTime(4200, when);
		filter.frequency.setTargetAtTime(500, when, 0.06);
		level *= 0.8;
		amp.gain.exponentialRampToValueAtTime(level, when + 0.002);
		amp.gain.setTargetAtTime(0.0001, when + 0.002, 0.12);
	}
	else if (role === 'bell') {
		// two-operator FM: a sine modulating a sine 3.5 times lower, brightest at the start
		add_osc('sine', 0);
		const modulator = audio.createOscillator();
		modulator.frequency.value = frequency * 3.5;
		const depth = audio.createGain();
		depth.gain.setValueAtTime(frequency * 2.5, when);
		depth.gain.setTargetAtTime(frequency * 0.15, when, 0.18);
		modulator.connect(depth).connect(oscillators[0].frequency);
		modulator.start(when);
		oscillators.push(modulator);
		filter.frequency.value = 9000;
		level *= 0.9;
		amp.gain.exponentialRampToValueAtTime(level, when + 0.003);
		amp.gain.setTargetAtTime(0.0001, when + 0.003, 0.45);
		release_seconds = 0.5;
	}
	else {     // lead
		add_osc('sawtooth', 0);
		add_osc('square', 1200);    // an octave up, quietly, for some edge
		filter.Q.value = 4;
		filter.frequency.setValueAtTime(3500, when);
		filter.frequency.setTargetAtTime(1400, when, 0.15);
		level *= 0.5;
		amp.gain.exponentialRampToValueAtTime(level, when + 0.005);
		amp.gain.setTargetAtTime(level * 0.7, when + 0.005, 0.2);
	}
	filter.connect(amp).connect(bus(channel));
	voices.set(channel + ':' + note, {
		release(at) {
			amp.gain.cancelScheduledValues(at);
			amp.gain.setTargetAtTime(0.0001, at, release_seconds / 3);
			for (const osc of oscillators)
				osc.stop(at + release_seconds + 0.2);
		},
	});
}

function poly_note_off(channel, note, when) {
	const key = channel + ':' + note;
	const voice = voices.get(key);
	if (!voice)
		return;
	voices.delete(key);
	voice.release(when);
}

// ─── by role

function synth_note_on(channel, note, velocity, when) {
	const role = voice_role(channel);
	if (role === 'drums')
		play_drum(note, velocity, when);
	else if (role === 'acid')
		acid_note_on(channel, note, velocity, when);
	else
		poly_note_on(role, channel, note, velocity, when);
}

function synth_note_off(channel, note, when) {
	const role = voice_role(channel);
	if (role === 'acid')
		acid_note_off(channel, note, when);
	else if (role !== 'drums')
		poly_note_off(channel, note, when);
}

function synth_channel_off(channel, when) {
	for (const key of [...voices.keys()]) {
		const [voice_channel, note] = key.split(':').map(Number);
		if (voice_channel === channel)
			poly_note_off(voice_channel, note, when);
	}
	const acid = acid_voices.get(channel);
	if (acid)
		acid_note_off(channel, acid.note, when);
}

// ─── MIDI from the example ───────────────────────────────────────────────────

// due_in_ms: how long from now the example wants this to sound (it runs a little ahead).
// The bytes of one message: real-time messages (clock, start, stop) are one byte, program
// change, channel pressure, MTC quarter frame and song select are two.
function midi_bytes(status, data1, data2) {
	const type = status & 0xF0;
	if (status >= 0xF4)
		return [status];
	if (type === 0xC0 || type === 0xD0 || status === 0xF1 || status === 0xF3)
		return [status, data1];
	return [status, data1, data2];
}

function on_midi(status, data1, data2, due_in_ms) {
	const delay_ms = Math.min(Math.max(due_in_ms, 0), MAX_DELAY_MS);
	const type = status & 0xF0;
	const channel = status & 0x0F;
	const is_note_on = type === 0x90 && data2 > 0;
	if (is_note_on)
		log_note(channel, data1, data2);

	// clock, start, stop: to every MIDI output in use, so what's playing parts stays in time
	if (status >= 0xF0) {
		const bytes = midi_bytes(status, data1, data2);
		for (const port of ports_in_use())
			port.send(bytes, performance.now() + delay_ms);
		return;
	}

	const destination = part_destination(channel);
	if (destination === 'off')
		return;
	if (destination !== 'synth') {
		destination.send(midi_bytes(status, data1, data2), performance.now() + delay_ms);
		return;
	}
	if (!audio || audio.state !== 'running')
		return;
	const when = audio.currentTime + delay_ms / 1000;
	if (is_note_on)
		synth_note_on(channel, data1, data2, when);
	else if (type === 0x80 || type === 0x90)
		synth_note_off(channel, data1, when);
	else if (type === 0xB0 && (data1 === 123 || data1 === 120))    // All Notes Off / All Sound Off
		synth_channel_off(channel, when);
}

function synth_channel_off(channel, when) {
	for (const key of [...voices.keys()]) {
		const [voice_channel, note] = key.split(':').map(Number);
		if (voice_channel === channel)
			synth_note_off(voice_channel, note, when);
	}
}

// ─── Web MIDI outputs ────────────────────────────────────────────────────────
// The main choice (#output) is where everything goes, unless a part has its own (#parts): each
// part, ie each channel the example names, can go to the built-in synth, a MIDI output, or
// nowhere. A synth in another browser tab can be one: give it a virtual MIDI cable (loopMIDI on
// Windows, the IAC driver on a Mac) as its input, and pick that cable here.

const ROUTES_KEY = 'kipple-routes-' + name;
let part_routes = {};       // channel (from 0) -> 'synth', 'off', or a MIDI output's name
try {
	part_routes = JSON.parse(localStorage.getItem(ROUTES_KEY) || '{}');
} catch (error) {
	// no storage: every part follows the main choice
}
let midi_access = null;

function midi_port_named(port_name) {
	if (!midi_access)
		return null;
	for (const port of midi_access.outputs.values()) {
		if (port.name === port_name)
			return port;
	}
	return null;
}

// 'synth', 'off', or a MIDI output
function part_destination(channel) {
	const route = part_routes[channel];
	if (route === 'synth' || route === 'off')
		return route;
	if (route) {
		const port = midi_port_named(route);
		if (port)
			return port;
	}
	return output || 'synth';      // no choice of its own, or its output isn't there: the main one
}

function ports_in_use() {
	const ports = new Set();
	if (output)
		ports.add(output);
	for (let channel = 0; channel < 16; channel++) {
		const destination = part_destination(channel);
		if (destination !== 'synth' && destination !== 'off')
			ports.add(destination);
	}
	return ports;
}

// Each part the example names, as [channel from 0, name], drums first
function named_parts() {
	const parts = [[DRUM_CHANNEL, 'Drums']];
	for (const [channel, voice] of Object.entries(example.voices || {}))
		parts.push([Number(channel) - 1, voice[1]]);
	return parts;
}

function add_option(select, value, label) {
	const option = document.createElement('option');
	option.value = value;
	option.textContent = label;
	select.append(option);
}

// The list of parts and their outputs, rebuilt when the MIDI outputs change
function build_parts() {
	const list = $('parts');
	list.textContent = '';
	for (const [channel, part_name] of named_parts()) {
		const row = document.createElement('label');
		row.className = 'part';
		const title = document.createElement('span');
		title.textContent = part_name;
		const select = document.createElement('select');
		add_option(select, '', 'As above');
		add_option(select, 'synth', 'Built-in synth');
		add_option(select, 'off', 'Off');
		if (midi_access) {
			for (const port of midi_access.outputs.values())
				add_option(select, port.name, port.name);
		}
		const route = part_routes[channel];
		select.value = route || '';
		if (select.value !== (route || '')) {
			// its output isn't connected now: keep the choice, and say so
			add_option(select, route, route + ' (not connected)');
			select.value = route;
		}
		select.addEventListener('change', () => {
			part_off(channel);
			if (select.value === '')
				delete part_routes[channel];
			else
				part_routes[channel] = select.value;
			try {
				localStorage.setItem(ROUTES_KEY, JSON.stringify(part_routes));
			} catch (error) {
				// it just won't be remembered
			}
		});
		row.append(title, select);
		list.append(row);
	}
}

function fill_main_choice() {
	const select = $('output');
	const chosen = output ? output.name : 'synth';
	select.textContent = '';
	add_option(select, 'synth', 'Built-in synth');
	for (const port of midi_access.outputs.values())
		add_option(select, port.name, port.name);
	select.value = chosen;
	if (select.value !== chosen) {
		// the chosen output has gone
		select.value = 'synth';
		output = null;
	}
}

$('midi').addEventListener('click', async () => {
	if (!navigator.requestMIDIAccess) {
		alert('This browser has no Web MIDI. Try Chrome, Edge or Firefox.');
		return;
	}
	try {
		midi_access = await request_midi_access();
		if (
			midi_access.outputs.size === 0
			&& midi_access.inputs.size === 0
		)
			alert('No MIDI devices found.');
		fill_main_choice();
		build_parts();
		build_devices();
		midi_access.addEventListener('statechange', () => {
			fill_main_choice();
			build_parts();
			build_devices();
		});
		$('midi').hidden = true;
	}
	catch (error) {
		alert('MIDI access was refused: ' + error.message);
	}
});

// With SysEx where the program has USB devices to plug in: controllers like the APC40 need it.
async function request_midi_access() {
	if (!has_usb_slots())
		return navigator.requestMIDIAccess();
	try {
		return await navigator.requestMIDIAccess({ sysex: true });
	}
	catch (error) {
		console.warn('No SysEx (' + error.message + '): asking without');
		return navigator.requestMIDIAccess();
	}
}

// ─── USB MIDI devices ─────────────────────────────────────────────────────────
// A program with kipple_usb_plug has USB MIDI slots, as the Teensy has a USB host port. A Web
// MIDI input can be plugged into one as a device it knows (KIPPLE_PAGE.usb_devices): it gets
// that device's vendor and product ID, so the program treats it as that device, and what the
// program sends back goes to the Web MIDI output of the same name. Known names plug themselves in.

const USB_DEVICES = PAGE.usb_devices || [];
const DEVICES_KEY = 'kipple-devices-' + name;
let device_choices = {};    // input port name -> a USB_DEVICES name, or '' to leave it unplugged
try {
	device_choices = JSON.parse(localStorage.getItem(DEVICES_KEY) || '{}');
} catch (error) {
	// no storage: known devices plug themselves in
}
const plugged = new Map();  // input port name -> { slot, input, output }

function has_usb_slots() {
	return Boolean(
		kipple
		&& kipple._kipple_usb_plug
		&& kipple._kipple_usb_slot_count() > 0
	);
}

function known_device_for(port_name) {
	return USB_DEVICES.find((device) => device.match.test(port_name));
}

function chosen_device_for(port_name) {
	if (port_name in device_choices)
		return USB_DEVICES.find((device) => device.name === device_choices[port_name]);
	return known_device_for(port_name);
}

function output_named(port_name) {
	for (const port of midi_access.outputs.values()) {
		if (port.name === port_name)
			return port;
	}
	return null;
}

function free_usb_slot() {
	for (let slot = 0; slot < kipple._kipple_usb_slot_count(); slot++) {
		if (!kipple._kipple_usb_slot_used(slot))
			return slot;
	}
	return -1;
}

function plug_device(input, device) {
	const slot = free_usb_slot();
	if (slot < 0) {
		console.warn('No free USB slot for ' + input.name);
		return;
	}
	const label = kipple.lengthBytesUTF8(device.name) + 1;
	const pointer = kipple._malloc(label);
	kipple.stringToUTF8(device.name, pointer, label);
	const ok = kipple._kipple_usb_plug(slot, device.vendor, device.product, pointer);
	kipple._free(pointer);
	if (!ok)
		return;
	const buffer = kipple._kipple_usb_buffer();
	const buffer_size = kipple._kipple_usb_buffer_size();
	input.onmidimessage = (event) => {
		if (event.data.length > buffer_size)
			return;
		kipple.HEAPU8.set(event.data, buffer);
		kipple._kipple_usb_feed(slot, event.data.length);
	};
	plugged.set(input.name, { slot, input, output: output_named(input.name), device });
	console_line('[page] ' + input.name + ' plugged into USB slot ' + (slot + 1) + ' as ' + device.name);
}

function unplug_device(port_name) {
	const entry = plugged.get(port_name);
	if (!entry)
		return;
	entry.input.onmidimessage = null;
	kipple._kipple_usb_unplug(entry.slot);
	plugged.delete(port_name);
	console_line('[page] ' + port_name + ' unplugged from USB slot ' + (entry.slot + 1));
}

// What the program sends to a device: to its Web MIDI output, straight away
function on_usb_midi(slot, bytes) {
	for (const entry of plugged.values()) {
		if (entry.slot !== slot)
			continue;
		if (!entry.output)
			entry.output = output_named(entry.input.name);
		if (entry.output)
			entry.output.send(bytes);
		return;
	}
}

// Plugs in what should be, unplugs what's gone, and lists the inputs with their choices
function build_devices() {
	if (
		!has_usb_slots()
		|| !midi_access
	)
		return;
	const inputs = new Map();
	for (const input of midi_access.inputs.values())
		inputs.set(input.name, input);
	for (const port_name of [...plugged.keys()]) {
		const wanted = chosen_device_for(port_name);
		if (
			!inputs.has(port_name)
			|| !wanted
			|| wanted !== plugged.get(port_name).device
		)
			unplug_device(port_name);
	}
	for (const [port_name, input] of inputs) {
		const device = chosen_device_for(port_name);
		if (
			device
			&& !plugged.has(port_name)
		)
			plug_device(input, device);
	}

	const list = $('devices');
	list.textContent = '';
	for (const [port_name] of inputs) {
		const row = document.createElement('label');
		row.className = 'part';
		const title = document.createElement('span');
		title.textContent = port_name;
		const select = document.createElement('select');
		add_option(select, '', 'Not plugged in');
		for (const device of USB_DEVICES)
			add_option(select, device.name, 'As ' + device.name);
		const device = chosen_device_for(port_name);
		select.value = device ? device.name : '';
		select.addEventListener('change', () => {
			device_choices[port_name] = select.value;
			try {
				localStorage.setItem(DEVICES_KEY, JSON.stringify(device_choices));
			} catch (error) {
				// it just won't be remembered
			}
			build_devices();
		});
		row.append(title, select);
		list.append(row);
	}
	$('devices-box').hidden = inputs.size === 0;
}

$('output').addEventListener('change', (event) => {
	all_notes_off();
	output = midi_port_named(event.target.value);
});

// Stops what a part has playing, wherever it goes
function part_off(channel) {
	if (audio)
		synth_channel_off(channel, audio.currentTime);
	const destination = part_destination(channel);
	if (destination !== 'synth' && destination !== 'off')
		destination.send([0xB0 | channel, 123, 0]);
}

function all_notes_off() {
	if (audio) {
		for (let channel = 0; channel < 16; channel++)
			synth_channel_off(channel, audio.currentTime);
	}
	for (const port of ports_in_use()) {
		for (let channel = 0; channel < 16; channel++)
			port.send([0xB0 | channel, 123, 0]);
	}
}

build_parts();

// ─── the serial console ──────────────────────────────────────────────────────
// What the program prints to Serial, and (if it has kipple_serial_input) a line to type into
// it, as with the Teensy's serial monitor.

const CONSOLE_LINES = 400;
const console_lines = [];
let console_queued = false;

function console_line(text, is_error = false) {
	if (is_error)
		console.warn(text);
	console_lines.push(text);
	if (console_lines.length > CONSOLE_LINES)
		console_lines.splice(0, console_lines.length - CONSOLE_LINES);
	if (console_queued)
		return;
	console_queued = true;
	requestAnimationFrame(show_console);    // a lot can be printed at once: draw it once a frame
}

function show_console() {
	console_queued = false;
	const box = $('console');
	if (!box || $('console-box').hidden)
		return;
	const at_bottom = box.scrollTop + box.clientHeight >= box.scrollHeight - 4;
	box.textContent = console_lines.join('\n');
	if (at_bottom)
		box.scrollTop = box.scrollHeight;    // follow along, unless scrolled up to read
}

const console_history = [];
let history_position = 0;

function send_console_line() {
	const line = $('console-input').value;
	$('console-input').value = '';
	if (line !== '') {
		console_history.push(line);
		history_position = console_history.length;
	}
	console_line('> ' + line);
	const length = kipple.lengthBytesUTF8(line) + 1;
	const pointer = kipple._malloc(length);
	kipple.stringToUTF8(line, pointer, length);
	kipple._kipple_serial_input(pointer);
	kipple._free(pointer);
}

function build_console() {
	$('console-box').hidden = false;
	$('console-box').addEventListener('toggle', show_console);
	if (!kipple._kipple_serial_input || !kipple._malloc)
		return;
	$('console-form').hidden = false;
	$('console-form').addEventListener('submit', (event) => {
		event.preventDefault();
		send_console_line();
	});
	// keys typed here are for the console, not the screen's controls
	$('console-input').addEventListener('keydown', (event) => {
		event.stopPropagation();
		if (event.key === 'ArrowUp' && history_position > 0) {
			history_position--;
			$('console-input').value = console_history[history_position];
			event.preventDefault();
		}
		else if (event.key === 'ArrowDown' && history_position < console_history.length) {
			history_position++;
			$('console-input').value = console_history[history_position] || '';
			event.preventDefault();
		}
	});
}

// ─── controls ────────────────────────────────────────────────────────────────

function turn(clicks) {
	if (kipple)
		kipple._kipple_turn(clicks);
}

// The example only looks at its buttons between animation frames, so a press shorter than a
// frame could be missed: every press lasts at least this long.
const MIN_PRESS_MS = 60;
const pressed_at = [0, 0, 0];
const release_timers = [null, null, null];

function press(which, down) {
	if (!kipple)
		return;
	clearTimeout(release_timers[which]);
	if (down) {
		pressed_at[which] = performance.now();
		kipple._kipple_button(which, 1);
		return;
	}
	const wait = MIN_PRESS_MS - (performance.now() - pressed_at[which]);
	if (wait <= 0) {
		kipple._kipple_button(which, 0);
		return;
	}
	release_timers[which] = setTimeout(() => kipple._kipple_button(which, 0), wait);
}

function hold(button_id, which) {
	const button = $(button_id);
	const set = (down) => {
		button.classList.toggle('down', down);
		press(which, down);
	};
	button.addEventListener('pointerdown', (event) => {
		event.preventDefault();     // don't take keyboard focus, or Enter would press this button too
		button.setPointerCapture(event.pointerId);
		set(true);
	});
	button.addEventListener('pointerup', () => set(false));
	button.addEventListener('pointercancel', () => set(false));
}

// The turn buttons repeat while held, like holding a key (and like the remote viewer).
const REPEAT_DELAY_MS = 350;
const REPEAT_EVERY_MS = 90;
for (const [button_id, clicks] of [['left', -1], ['right', 1]]) {
	const button = $(button_id);
	let delay_timer = null;
	let repeat_timer = null;
	const stop = () => {
		clearTimeout(delay_timer);
		clearInterval(repeat_timer);
		button.classList.remove('down');
	};
	button.addEventListener('pointerdown', (event) => {
		event.preventDefault();     // no focus, as above
		button.setPointerCapture(event.pointerId);
		button.classList.add('down');
		turn(clicks);
		delay_timer = setTimeout(() => { repeat_timer = setInterval(() => turn(clicks), REPEAT_EVERY_MS); }, REPEAT_DELAY_MS);
	});
	button.addEventListener('pointerup', stop);
	button.addEventListener('pointercancel', stop);
}
hold('push', 0);
hold('back', 1);
hold('select', 2);

// the remote viewer's keys: Enter or b push, Backspace or a back, n select
const KEY_BUTTONS = { Enter: 0, b: 0, Backspace: 1, Escape: 1, a: 1, n: 2 };
const held_keys = new Set();

document.addEventListener('keydown', (event) => {
	if (!example.screen || event.target.tagName === 'SELECT' || event.target.tagName === 'INPUT')
		return;
	if (event.key === 'ArrowRight' || event.key === 'ArrowUp' || event.key === 'f')
		turn(1);
	else if (event.key === 'ArrowLeft' || event.key === 'ArrowDown' || event.key === 'd')
		turn(-1);
	else if (event.key in KEY_BUTTONS && !held_keys.has(event.key)) {
		held_keys.add(event.key);
		press(KEY_BUTTONS[event.key], true);
	}
	else if (!event.repeat && run_action_for_key(event.key)) {
		// done
	}
	else
		return;
	event.preventDefault();
});

function run_action_for_key(key) {
	for (const [label, action_key] of Object.entries(ACTION_KEYS)) {
		if (action_key === key && action_index_by_label.has(label)) {
			kipple._kipple_action(action_index_by_label.get(label));
			return true;
		}
	}
	return false;
}

document.addEventListener('keyup', (event) => {
	if (!held_keys.delete(event.key))
		return;
	press(KEY_BUTTONS[event.key], false);
});

let wheel_total = 0;
$('screen').addEventListener('wheel', (event) => {
	event.preventDefault();
	wheel_total += event.deltaY;
	while (Math.abs(wheel_total) >= 60) {
		const clicks = Math.sign(wheel_total);
		turn(clicks);
		wheel_total -= clicks * 60;
	}
}, { passive: false });

$('pot').addEventListener('input', (event) => {
	$('pot-value').textContent = event.target.value;
	if (kipple)
		kipple._kipple_pot(Number(event.target.value));
});

$('start').addEventListener('click', () => {
	$('start').hidden = true;
	try {
		start_audio();
		audio.resume();
	}
	catch (error) {
		$('description').textContent += ' (No sound: this browser has no Web Audio.)';
	}
	if (example.screen)
		$('screen').focus();
});

// ─── screen ──────────────────────────────────────────────────────────────────

const canvas = $('screen');
const context = canvas.getContext('2d');
let image = null;

function draw() {
	requestAnimationFrame(draw);
	if (!kipple || !example.screen)
		return;
	const pointer = kipple._kipple_framebuffer();
	if (!pointer)
		return;
	const width = kipple._kipple_width();
	const height = kipple._kipple_height();
	if (canvas.width !== width || canvas.height !== height || !image) {
		canvas.width = width;
		canvas.height = height;
		canvas.style.aspectRatio = width + ' / ' + height;
		image = context.createImageData(width, height);
	}
	const pixels = kipple.HEAPU16.subarray(pointer >> 1, (pointer >> 1) + width * height);
	const rgba = image.data;
	for (let i = 0, j = 0; i < pixels.length; i++, j += 4) {
		const c = pixels[i];
		rgba[j] = ((c >> 11) & 31) * 255 / 31;
		rgba[j + 1] = ((c >> 5) & 63) * 255 / 63;
		rgba[j + 2] = (c & 31) * 255 / 31;
		rgba[j + 3] = 255;
	}
	context.putImageData(image, 0, 0);
}

// ─── the example's knobs and buttons ────────────────────────────────────────
// The example declares these (desktop_add_knob(), desktop_add_action()); the page just draws them.

const KNOB_SWEEP = 270;          // degrees from fully left to fully right
const DRAG_FULL_RANGE_PX = 180;  // dragging this far covers the whole range

function arc_point(angle_degrees, radius) {
	const radians = (angle_degrees - 90) * Math.PI / 180;
	return [32 + radius * Math.cos(radians), 32 + radius * Math.sin(radians)];
}

function arc_path(from_degrees, to_degrees, radius) {
	const [x1, y1] = arc_point(from_degrees, radius);
	const [x2, y2] = arc_point(to_degrees, radius);
	const large = to_degrees - from_degrees > 180 ? 1 : 0;
	return `M ${x1} ${y1} A ${radius} ${radius} 0 ${large} 1 ${x2} ${y2}`;
}

// A knob from 0 to 1. on_set(value) is called as it's turned; position(), if given, is where it
// really is (refresh() follows it); reset_to is where a double-click puts it.
function make_knob(label, start, { on_set, position = null, reset_to = start }) {
	const element = document.createElement('div');
	element.className = 'knob';
	element.innerHTML = `
		<svg viewBox="0 0 64 64" aria-hidden="true">
			<path class="track" fill="none" stroke="#3a3e45" stroke-width="6" stroke-linecap="round"/>
			<path class="level" fill="none" stroke="var(--accent)" stroke-width="6" stroke-linecap="round"/>
			<circle cx="32" cy="32" r="19" fill="#2f3339"/>
			<line class="pointer" x1="32" y1="32" x2="32" y2="16" stroke="var(--text)" stroke-width="3" stroke-linecap="round"/>
		</svg>
		<div class="name"></div>
		<div class="value"></div>`;
	element.querySelector('.name').textContent = label;
	element.querySelector('.track').setAttribute('d', arc_path(-KNOB_SWEEP / 2, KNOB_SWEEP / 2, 26));
	element.title = label + ' (drag up/down, scroll, double-click to reset)';

	let value = start;
	const show = () => {
		const angle = -KNOB_SWEEP / 2 + value * KNOB_SWEEP;
		const level = element.querySelector('.level');
		if (value > 0.001)
			level.setAttribute('d', arc_path(-KNOB_SWEEP / 2, angle, 26));
		else
			level.setAttribute('d', '');
		element.querySelector('.pointer').setAttribute('transform', `rotate(${angle} 32 32)`);
		element.querySelector('.value').textContent = Math.round(value * 100) + '%';
	};
	const set = (new_value) => {
		value = Math.min(Math.max(new_value, 0), 1);
		show();
		on_set(value);
	};

	let drag_start_y = 0;
	let drag_start_value = 0;
	let dragging = false;
	element.addEventListener('pointerup', () => { dragging = false; });
	element.addEventListener('pointercancel', () => { dragging = false; });
	element.addEventListener('pointerdown', (event) => {
		event.preventDefault();
		dragging = true;
		element.setPointerCapture(event.pointerId);
		drag_start_y = event.clientY;
		drag_start_value = value;
	});
	element.addEventListener('pointermove', (event) => {
		if (!element.hasPointerCapture(event.pointerId))
			return;
		set(drag_start_value + (drag_start_y - event.clientY) / DRAG_FULL_RANGE_PX);
	});
	element.addEventListener('wheel', (event) => {
		event.preventDefault();
		set(value - Math.sign(event.deltaY) * 0.02);
	}, { passive: false });
	element.addEventListener('dblclick', () => set(reset_to));
	// Follow where the knob really is: loading a patch moves the example's knobs.
	element.refresh = () => {
		if (
			dragging
			|| position === null
		)
			return;
		value = position();
		show();
	};
	show();
	return element;
}

const knob_elements = [];

const OPEN_BANK_KEY = 'kipple-open-bank-' + name;

// Show one bank (or none, folded away) and remember which.
function open_bank(bank_name) {
	for (const tab of $('bank-tabs').children)
		tab.classList.toggle('open', tab.dataset.bank === bank_name);
	for (const bank of $('banks').children)
		bank.hidden = bank.dataset.bank !== bank_name;
	try {
		localStorage.setItem(OPEN_BANK_KEY, bank_name);
	} catch (error) {
		// no storage here: it just won't be remembered
	}
	update_drawer_space();
}

// On a phone the knobs are a drawer over the bottom of the page: leave room for it.
function update_drawer_space() {
	const height = $('knob-section').getBoundingClientRect().height;
	document.body.style.setProperty('--drawer-height', Math.ceil(height) + 'px');
}

const banks = new Map();     // bank name -> its knobs' element

// The bank's element, making it and its tab the first time.
function get_bank(bank_name) {
	if (banks.has(bank_name))
		return banks.get(bank_name);
	const bank = document.createElement('div');
	bank.className = 'knobs';
	bank.dataset.bank = bank_name;
	$('banks').append(bank);
	banks.set(bank_name, bank);

	const tab = document.createElement('button');
	tab.textContent = bank_name;
	tab.dataset.bank = bank_name;
	tab.addEventListener('pointerdown', (event) => event.preventDefault());    // no focus
	tab.addEventListener('click', () => {
		// the open tab folds the knobs away; another tab opens its bank
		if (tab.classList.contains('open'))
			open_bank('');
		else
			open_bank(bank_name);
	});
	$('bank-tabs').append(tab);
	return bank;
}

// The example's knobs, by bank, then the Synth bank for the built-in synth.
function build_knobs() {
	let count = 0;
	if (kipple._kipple_knob_count)
		count = kipple._kipple_knob_count();
	for (let i = 0; i < count; i++) {
		const bank_name = kipple.UTF8ToString(kipple._kipple_knob_bank(i));
		const label = kipple.UTF8ToString(kipple._kipple_knob_label(i));
		const knob = make_knob(label, kipple._kipple_knob_initial(i), {
			on_set: (value) => kipple._kipple_knob(i, value),
			position: () => kipple._kipple_knob_position(i),
		});
		knob_elements.push(knob);
		get_bank(bank_name).append(knob);
	}
	build_mix_knobs();
	build_synth_knobs();
	$('knob-section').hidden = false;
	document.body.classList.add('has-drawer');

	let start_bank = banks.keys().next().value;
	try {
		const saved = localStorage.getItem(OPEN_BANK_KEY);
		if (saved !== null && (saved === '' || banks.has(saved)))
			start_bank = saved;
	} catch (error) {
		// no storage: open the first bank
	}
	open_bank(start_bank);
	window.addEventListener('resize', update_drawer_space);
}

const SYNTH_KNOBS = [
	['Cutoff', 'cutoff'],
	['Resonance', 'resonance'],
	['Env mod', 'env_mod'],
	['Decay', 'decay'],
	['Accent', 'accent'],
	['Drive', 'drive', update_drive],
	['Delay', 'delay', update_delay],
];

// A level for each part (drums, and each channel the example names), to bring one up or drop it.
function build_mix_knobs() {
	const bank = get_bank('Mix');
	const parts = [[DRUM_CHANNEL, 'Drums']];
	for (const [channel, [role, part_name]] of Object.entries(example.voices || {}))
		parts.push([Number(channel) - 1, part_name]);
	for (const [channel, label] of parts) {
		bank.append(make_knob(label, mix_level(channel), {
			reset_to: default_mix_level(channel),
			on_set: (value) => set_mix_level(channel, value),
		}));
	}
}

function build_synth_knobs() {
	const bank = get_bank('Synth');
	for (const [label, key, update] of SYNTH_KNOBS) {
		bank.append(make_knob(label, synth[key], {
			reset_to: SYNTH_DEFAULTS[key],
			on_set: (value) => {
				synth[key] = value;
				if (update)
					update();
				try {
					localStorage.setItem(SYNTH_KEY, JSON.stringify(synth));
				} catch (error) {
					// no storage: it just won't be remembered
				}
			},
		}));
	}
}

// keys for actions, by the label the example gives them
const ACTION_KEYS = { 'Tap tempo': 't' };
const action_index_by_label = new Map();

function build_transport() {
	if (!kipple._kipple_action_count)
		return;
	const count = kipple._kipple_action_count();
	for (let i = 0; i < count; i++) {
		const label = kipple.UTF8ToString(kipple._kipple_action_label(i));
		const button = document.createElement('button');
		button.textContent = label;
		if (label in ACTION_KEYS)
			button.title = 'Key: ' + ACTION_KEYS[label];
		// on press, not release, so a tap lands when the finger does
		button.addEventListener('pointerdown', (event) => {
			event.preventDefault();      // no focus
			kipple._kipple_action(i);
		});
		button.addEventListener('click', (event) => {
			if (event.detail === 0)      // from the keyboard (Enter or Space)
				kipple._kipple_action(i);
		});
		$('transport').append(button);
		action_index_by_label.set(label, i);
	}
	$('transport').hidden = count === 0;
}

function refresh_knobs() {
	for (const knob of knob_elements)
		knob.refresh();
}

// ─── patches: save, load, download, upload ───────────────────────────────────
// The example saves its patch to a file in the browser's memory (lost on reload). Save keeps a
// copy in this browser's storage, with the time; Load picks one of those (the newest 12 are
// kept). Download and Upload move a patch as a .txt file, named with the time, so a new download
// doesn't replace an old one.

const SAVED_PATCHES_KEY = 'kipple-patches-' + name;
const OLD_PATCH_KEY = 'kipple-patch-' + name;     // one save, before there was a list
const MAX_SAVED_PATCHES = 12;      // a patch can be 80 KB, and browsers keep about 5 MB

function patch_status(text) {
	$('patch-status').textContent = text;
}

function read_patch_file() {
	const path = kipple.UTF8ToString(kipple._kipple_patch_file());
	try {
		return kipple.FS.readFile(path, { encoding: 'utf8' });
	} catch (error) {
		return null;
	}
}

function load_patch_text(text) {
	const path = kipple.UTF8ToString(kipple._kipple_patch_file());
	kipple.FS.writeFile(path, text);
	const ok = kipple._kipple_patch_load();
	refresh_knobs();
	return ok;
}

// 2026-12-29 03:45:12, in local time
function timestamp(date, separator = ' ', time_separator = ':') {
	const two = (n) => String(n).padStart(2, '0');
	return date.getFullYear() + '-' + two(date.getMonth() + 1) + '-' + two(date.getDate())
		+ separator + two(date.getHours()) + time_separator + two(date.getMinutes())
		+ time_separator + two(date.getSeconds());
}

function saved_patches() {
	try {
		const list = JSON.parse(localStorage.getItem(SAVED_PATCHES_KEY) || '[]');
		const old = localStorage.getItem(OLD_PATCH_KEY);
		if (old) {
			list.push({ when: 'earlier', text: old });
			localStorage.removeItem(OLD_PATCH_KEY);
			localStorage.setItem(SAVED_PATCHES_KEY, JSON.stringify(list));
		}
		return list;
	} catch (error) {
		return [];
	}
}

// The firmware's patch as it is now, or null.
function current_patch() {
	if (!kipple._kipple_patch_save()) {
		patch_status('Save failed');
		return null;
	}
	return read_patch_file();
}

function save_patch() {
	const text = current_patch();
	if (text === null)
		return;
	const when = timestamp(new Date());
	const list = saved_patches();
	list.unshift({ when, text });
	// keep what fits: the newest first
	for (let keep = Math.min(list.length, MAX_SAVED_PATCHES); keep > 0; keep--) {
		try {
			localStorage.setItem(SAVED_PATCHES_KEY, JSON.stringify(list.slice(0, keep)));
			patch_status('Saved ' + when);
			update_saved_list();
			return;
		} catch (error) {
			// too big for the browser: drop the oldest and try again
		}
	}
	patch_status('This browser won\'t keep it: use Download');
}

function update_saved_list() {
	const select = $('patch-load');
	select.textContent = '';
	const list = saved_patches();
	const title = document.createElement('option');
	title.value = '';
	title.textContent = list.length ? 'Load…' : 'Load (nothing saved)';
	select.append(title);
	list.forEach((patch, index) => {
		const option = document.createElement('option');
		option.value = String(index);
		option.textContent = patch.when;
		select.append(option);
	});
	select.value = '';
}

function load_saved_patch(index) {
	const patch = saved_patches()[index];
	if (!patch)
		return;
	if (load_patch_text(patch.text))
		patch_status('Loaded ' + patch.when);
	else
		patch_status('Load failed');
}

function download_patch() {
	const text = current_patch();
	if (text === null)
		return;
	const link = document.createElement('a');
	link.href = URL.createObjectURL(new Blob([text], { type: 'text/plain' }));
	link.download = 'kipple-' + name + '-' + timestamp(new Date(), '-', '') + '.txt';
	link.click();
	setTimeout(() => URL.revokeObjectURL(link.href), 1000);
	patch_status('Downloaded ' + link.download);
}

async function upload_patch(file) {
	const text = await file.text();
	if (load_patch_text(text))
		patch_status('Loaded ' + file.name);
	else
		patch_status('Couldn\'t load ' + file.name);
}

function build_patch() {
	if (!kipple._kipple_patch_file)
		return;
	if (kipple.UTF8ToString(kipple._kipple_patch_file()) === '')
		return;
	const add_button = (label, action) => {
		const button = document.createElement('button');
		button.textContent = label;
		button.addEventListener('pointerdown', (event) => event.preventDefault());    // no focus
		button.addEventListener('click', action);
		$('patch-buttons').append(button);
	};
	add_button('Save', save_patch);
	const select = document.createElement('select');
	select.id = 'patch-load';
	select.addEventListener('change', () => {
		if (select.value !== '')
			load_saved_patch(Number(select.value));
		select.value = '';
	});
	$('patch-buttons').append(select);
	add_button('Download', download_patch);
	add_button('Upload', () => $('patch-upload').click());
	update_saved_list();
	$('patch-upload').addEventListener('change', (event) => {
		const file = event.target.files[0];
		event.target.value = '';
		if (file)
			upload_patch(file);
	});
	$('patch-box').hidden = false;
	setInterval(refresh_knobs, 500);    // the screen's Storage page can load a patch too
}

// ─── load the example ────────────────────────────────────────────────────────

const script = document.createElement('script');
script.src = name + '.js';
script.onload = async () => {
	kipple = await createKipple({
		onMidi: on_midi,
		onUsbMidi: (slot, bytes) => on_usb_midi(slot, bytes),
		print: (text) => console_line(text),
		printErr: (text) => console_line(text, true),
	});
	build_knobs();
	build_transport();
	build_patch();
	build_console();
	if (example.pot) {
		const start = example.pot_start || 0;
		$('pot').value = start;
		$('pot-value').textContent = start;
		kipple._kipple_pot(start);
	}
	requestAnimationFrame(draw);
};
script.onerror = () => {
	$('description').textContent = `Couldn't load ${name}.js. Build it for the browser first.`;
};
document.head.append(script);
