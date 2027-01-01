#include "behaviours/behaviour_pcmidi.h"

#ifdef ENABLE_PC_MIDI_BEHAVIOUR

#include "parameters/MIDICCParameter.h"

#ifdef ENABLE_SCREEN
    #include "menuitems_lambda.h"
#endif

VirtualBehaviour_PCMIDI *behaviour_pcmidi = nullptr;

ParameterList *VirtualBehaviour_PCMIDI::initialise_parameters() {
    DeviceBehaviourUltimateBase::initialise_parameters();

    // labels must outlive the parameters
    static const char *const labels[] = { "CC 1", "CC 2", "CC 3", "CC 4", "CC 5", "CC 6", "CC 7", "CC 8" };
    static_assert(PC_MIDI_NUM_CC_OUTPUTS <= sizeof(labels) / sizeof(labels[0]), "add more labels");

    for (int i = 0 ; i < PC_MIDI_NUM_CC_OUTPUTS ; i++) {
        // configurable: CC number and channel are editable in the menu and saved with the project
        this->parameters->add(new MIDICCParameter<>(labels[i], this, PC_MIDI_FIRST_DEFAULT_CC + i, 1, true));
    }
    return this->parameters;
}

void VirtualBehaviour_PCMIDI::setup_saveable_settings() {
    DeviceBehaviourUltimateBase::setup_saveable_settings();
    DividedClockedBehaviour::setup_saveable_settings();
    // whether the computer gets clock is a setup choice, so it's saved with the project too
    register_setting(new VarSetting<bool>("clock_enabled", "Clock", &this->clock_enabled), SL_SCOPE_SCENE | SL_SCOPE_PROJECT);
}

#ifdef ENABLE_SCREEN
    MenuItemList *VirtualBehaviour_PCMIDI::make_menu_items() {
        MenuItemList *menuitems = DividedClockedBehaviour::make_menu_items();

        menuitems->add(new LambdaToggleControl("Clock out",
            [this](bool enabled) -> void {
                this->setClockEnabled(enabled);
                if (!enabled)
                    this->sendRealTime((uint8_t)midi::Stop);
            },
            [this]() -> bool { return this->isClockEnabled(); }
        ));

        return menuitems;
    }
#endif

#endif
