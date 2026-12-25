// Desktop sim: a "PC MIDI ports" menu page for picking the Windows MIDI ports usbMIDI uses.
// Sim only: it's added by desktop_main.cpp after the firmware's setup().
#ifdef DESKTOP_SIM

#include <Arduino.h>

#include <deque>
#include <string>
#include <vector>

#include "menu.h"
#include "menuitems_lambda.h"
#include "menuitems_lambda_selector.h"

#include "desktop_midi_ports.h"

using PortSelector = LambdaSelectorControl<int>;

static const int no_port = -1;

static std::vector<std::string> input_names, output_names;
// labels the selectors point at; only ever added to, so they stay valid across rescans
static std::deque<std::string> label_store;

static PortSelector *input_selector = nullptr;
static PortSelector *output_selector = nullptr;

static int index_of(const std::vector<std::string> &names, const std::string &name) {
	for (size_t i = 0; i < names.size(); i++)
		if (names[i] == name)
			return (int)i;
	return no_port;
}

static OptionList<PortSelector::option> *make_options(const std::vector<std::string> &names) {
	OptionList<PortSelector::option> *options = new OptionList<PortSelector::option>();
	options->add(PortSelector::option { .value = no_port, .label = "None" });
	for (size_t i = 0; i < names.size(); i++) {
		label_store.push_back(names[i]);
		options->add(PortSelector::option { .value = (int)i, .label = label_store.back().c_str() });
	}
	return options;
}

static void rescan() {
	input_names = desktop_midi_list_inputs();
	output_names = desktop_midi_list_outputs();
	if (input_selector)
		input_selector->set_available_values(make_options(input_names));
	if (output_selector)
		output_selector->set_available_values(make_options(output_names));
}

// a line of help text that can't be selected
class DesktopMidiHelpItem : public MenuItem {
	public:
	DesktopMidiHelpItem() : MenuItem("PC MIDI help", false, false) {}
	virtual int display(Coord pos, bool selected, bool opened) override {
		tft->setCursor(pos.x, pos.y);
		tft->setTextColor(C_WHITE, BLACK);
		tft->println("Use loopMIDI or Windows' loopback");
		tft->println("ports to link these to other apps.");
		tft->println("Don't let Out loop back into In,");
		tft->println("or the sim hears its own clock.");
		tft->println("Route notes with the matrix's");
		tft->println("'PC USB' and 'PC : Host' ports;");
		tft->println("clock and CCs out are on the");
		tft->println("'PC MIDI' behaviour page.");
		return tft->getCursorY();
	}
};

void desktop_midi_add_menu_page() {
	if (!menu)
		return;
	input_names = desktop_midi_list_inputs();
	output_names = desktop_midi_list_outputs();

	// add_page() also selects the new page; go back afterwards, so the sim starts where the firmware does
	const int previous_page = menu->get_selected_page_index();
	menu->add_page("PC MIDI ports", C_WHITE, false, "Settings");

	input_selector = new PortSelector(
		"MIDI In",
		[](int index) -> void {
			desktop_midi_open_input(index == no_port ? "" : input_names[index]);
			desktop_midi_save_config();
		},
		[]() -> int { return index_of(input_names, desktop_midi_input_name()); },
		nullptr,
		true
	);
	input_selector->set_available_values(make_options(input_names));
	menu->add(input_selector);

	output_selector = new PortSelector(
		"MIDI Out",
		[](int index) -> void {
			desktop_midi_open_output(index == no_port ? "" : output_names[index]);
			desktop_midi_save_config();
		},
		[]() -> int { return index_of(output_names, desktop_midi_output_name()); },
		nullptr,
		true
	);
	output_selector->set_available_values(make_options(output_names));
	menu->add(output_selector);

	menu->add(new LambdaActionItem("Rescan ports", []() -> void { rescan(); }));
	menu->add(new DesktopMidiHelpItem());

	menu->select_page(previous_page);
}

#endif
