#include "Config.h"

#if defined(ENABLE_SCREEN) && defined(ENABLE_PROGRESSION)

#include "behaviours/behaviour_progression.h"
#include "midi/midi_apcmini_display.h"

// todo: make a widget that indicates graphically the song structure
// so, loop over playlist; for each playlist position,
// draw the section repeat/2 times
// for each section, draw the chord progression
// each chord progression section should indicate the chord, inversion, and quality .. somehow

// todo: indicate whether the current section has been saved 

int ProgressionPinnedMenuItem::display(Coord pos, bool selected, bool opened) {
    int y = pos.y;
    //int x = 0;
    tft->setCursor(0, y);

    // make bar numbers bigger if we're in a scrollable menu
    if (menu->expand_pinned_level()>0) {
        tft->setTextSize(2); //menu->expand_pinned_level());
    } else {
        tft->setTextSize(0);
        tft->println("^^^^^^^^^^^^^^^^^^^^^^^^^");
        return tft->getCursorY()-12;
    }

    tft->setTextColor(C_WHITE, BLACK);
    
    //// headers for the columns
    tft->printf("Pos Cnt Sec Bar ");

    // indicate what page the APC is on
    if (get_apc_gate_page()==CLOCKS)
        tft->printf("Clk");
    else if (get_apc_gate_page()==SEQUENCES)
        tft->printf("Seq");
    else if (get_apc_gate_page()==SCENES)
        tft->printf("Snp");
    #ifdef ENABLE_APCMINI_PROGRESSIONS
        else if (get_apc_gate_page()==PROGRESSIONS)
            tft->printf("Prg");
    #endif
    #ifdef ENABLE_ACPMINI_PADS
        else if (get_apc_gate_page()==PADS)
            tft->printf("Pad");
    #endif
    else
        tft->printf("???");
    tft->println();
    
    // show playlist position information - green if playing, red if paused
    if (arranger->is_playlist_mode()) {
        tft->setTextColor(GREEN, BLACK);
    } else {
        tft->setTextColor(RED, BLACK);
    }
    tft->printf("%2i  ", arranger->playlist_position+1); //, NUM_PLAYLIST_SLOTS);

    tft->setTextColor(C_WHITE, BLACK);
    tft->printf("%i/%i ", arranger->current_section_plays+1, arranger->playlist.entries[arranger->playlist_position].repeats);
    // tft->printf("%3i ", arranger->current_section+1); //, NUM_SONG_SECTIONS);
    tft->print(get_section_name_short(arranger->current_section));
    tft->print(" ");

    // show bar position information - green if playing, red if paused
    if (arranger->is_playlist_mode() || arranger->is_section_mode()) {
        tft->setTextColor(GREEN, BLACK);
    } else {
        tft->setTextColor(RED, BLACK);
    }
    const uint8_t sec_len = arranger->song_sections[arranger->current_section].length;
    tft->printf("%i/%i ", max(0, (int)arranger->current_bar) + 1, (int)sec_len);
    tft->setTextColor(C_WHITE, BLACK);

    // indicate current apc page info
    if (get_apc_gate_page()==PROGRESSIONS) {
        tft->println(   
            behaviour_progression->current_mode==VirtualBehaviour_Progression::MODE::DEGREE ?       "Deg" : 
            behaviour_progression->current_mode==VirtualBehaviour_Progression::MODE::QUALITY ?      "Qlt" : 
            behaviour_progression->current_mode==VirtualBehaviour_Progression::MODE::INVERSION ?    "Inv" : 
            behaviour_progression->current_mode==VirtualBehaviour_Progression::MODE::PLAYLIST ?     "Pls" : "???"
        );
    } else {
        tft->println("---");
    }
    // todo: show current lock status


    // show the current chord playing
    scale_identity_t current_scale = conductor->global_scale_identity;
    // chord_identity_t current_chord = arranger->get_current_chord();
    chord_identity_t current_chord = conductor->global_chord_identity;
    // NOTE_OFF when no chord is set, which leaves the chord notes below blank
    int current_chord_root = quantise_get_root_pitch_for_degree(
        current_chord.degree,
        current_scale.root_note,
        current_scale.scale_number
    );
    tft->printf("% 8s ", get_chord_name(current_scale, current_chord));
    
    // show the notes from the current chord
    tft->setTextSize(0);
    int16_t position_x = tft->getCursorX();
    
    tft->printf(
        "%-4s %-4s", 
        current_scale.get_degree_roman(current_chord),
        current_chord.get_inversion_label()
    );

    tft->println();
    tft->setCursor(position_x, tft->getCursorY());
    for (size_t i = 0 ; i < PITCHES_PER_CHORD ; i++) {
        int note = get_quantise_pitch_chord_note(
            current_chord_root, 
            current_chord.type, 
            i, 
            get_global_scale_root(), 
            get_global_scale_type(), 
            current_chord.inversion, 
            true,
            false
        );
        if (note >= 0) {
            tft->printf("%-2s ", get_note_name_c(note, 1, false));
        } else {
            tft->printf("   ");
        }
    }
    tft->setTextSize(0);
    tft->println();

    y = tft->getCursorY() - 4;
    return y;
}



/*void ProgressionPinnedMenuItem::setup_progression_bar() {
    // show playlist position
    this->add(new NumberControl<int8_t>("PlayPos", &behaviour_progression->playlist_position, 0, 8, true, true));
    // show number of plays of this section
    this->add(new NumberControl<int8_t>("Plays", &behaviour_progression->current_section_plays, 0, 8, true, true));
    // show current section number
    this->add(new NumberControl<int8_t>("Section", &behaviour_progression->current_section, 0, 3, true, true));
    // show current bar number
    this->add(new NumberControl<int8_t>("Bar", &behaviour_progression->current_bar, 0, 7, true, true));
    // show current key, chord, inversion
}
*/

#endif