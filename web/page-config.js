// What kipple-replicant's page (web/kipple.js) shows for Penfield. See web/README.md.
window.KIPPLE_PAGE = {
	title: 'Penfield',
	subtitle: 'The Penfield firmware, compiled for the browser. Early days: the screen, menus and sequencers, with a built-in synth.',
	footer_html: 'Source: <a href="https://github.com/doctea/usb_midi_clocker">github.com/doctea/usb_midi_clocker</a>',
	default: 'penfield',
	examples: {
		penfield: {
			title: 'Penfield',
			screen: true,
			voices: { 1: ['acid', 'Ch 1'] },
			source_link: 'https://github.com/doctea/usb_midi_clocker',
			description: 'Penfield as it runs on the Teensy, minus the hardware: no USB or DIN MIDI devices, CV or gates yet. The page plays what Penfield sends to the PC ("PC : Host" in the MIDI matrix): to start with, the Euclidian drums and the Euclidian channel 1 bass. Route more there in the matrix to hear them. Nothing is saved yet: a reload starts afresh.',
		},
	},
};
