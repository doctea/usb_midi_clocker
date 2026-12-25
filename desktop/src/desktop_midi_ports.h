// Desktop sim: which Windows MIDI ports usbMIDI uses (one In, one Out).
#pragma once

#include <string>
#include <vector>

std::vector<std::string> desktop_midi_list_inputs();
std::vector<std::string> desktop_midi_list_outputs();

// Open the port with this name (exact match first, then a case-insensitive substring).
// An empty name closes the port.  Returns false if no port matches or it won't open.
bool desktop_midi_open_input(const std::string &name);
bool desktop_midi_open_output(const std::string &name);

// Names of the open ports ("" when closed).
const std::string &desktop_midi_input_name();
const std::string &desktop_midi_output_name();

// The saved choice lives in <sd folder>/desktop_midi.txt as "in=<name>" / "out=<name>" lines.
void desktop_midi_load_config(bool skip_input, bool skip_output);
void desktop_midi_save_config();

void desktop_midi_print_ports();
void desktop_midi_close_all();
