// What kipple-replicant's page (web/kipple.js) shows for Penfield. See web/README.md.
window.KIPPLE_PAGE = {
	title: 'Penfield',
	subtitle: 'The Penfield firmware, compiled for the browser: the screen, menus and sequencers, with knobs and a built-in synth.',
	footer_html: 'Source: <a href="https://github.com/doctea/usb_midi_clocker">github.com/doctea/usb_midi_clocker</a>',
	default: 'penfield',
	// Penfield's USB device behaviours, by their vendor and product IDs (include/behaviours/),
	// and the Web MIDI port names they show up as. Several share the APC mini's IDs: only the
	// devices with names to tell them apart are here.
	usb_devices: [
		{ name: 'APC40 mkII', match: /APC40 mkII/i, vendor: 0x09E8, product: 0x0029 },
		{ name: 'APC mini', match: /^APC MINI(?! mk2)/i, vendor: 0x09E8, product: 0x0028 },
		{ name: 'APC Key 25', match: /APC Key 25(?! mk2)/i, vendor: 0x09E8, product: 0x0027 },
		{ name: 'BeatStep', match: /BeatStep(?! Pro)/i, vendor: 0x1C75, product: 0x0206 },
		{ name: 'KeyStep', match: /KeyStep/i, vendor: 0x1C75, product: 0x0288 },
		{ name: 'MPK49', match: /MPK49/i, vendor: 0x09E8, product: 0x006B },
	],
	examples: {
		penfield: {
			title: 'Penfield',
			screen: true,
			// the channels web/src/web_penfield.cpp routes each part to on a fresh start
			voices: {
				1: ['pluck', 'Euclid'],
				2: ['acid', 'Acid'],
				3: ['bell', 'TM A', 0.6],
				4: ['lead', 'TM D', 0.6],
				5: ['pluck', 'FlexiArp'],
			},
			source_link: 'https://github.com/doctea/usb_midi_clocker',
			description: 'Penfield as it runs on the Teensy, minus the hardware: no USB or DIN MIDI devices, CV or gates. The page plays what Penfield sends to "PC : Host" in the MIDI matrix. A fresh start routes the Euclidian drums and channel 1, Acid A, Turing A and D, and FlexiArp there, each on its own channel with its own Mix knob. Route more in the matrix to hear them. The knobs are modulation sources: Rhythm, Arps, Turing, Acid and Harmony each drive a parameter, and the User knobs are free to assign in any parameter\'s slots. Use a MIDI device… lets each part go to its own MIDI output, and plugs in USB controllers Penfield knows (an APC40 mkII, say) as on the hardware. The Serial console takes Penfield\'s console commands. Projects you save stay in this browser; Start afresh forgets them.',
		},
	},
};
