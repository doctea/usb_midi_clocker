#pragma once

#include <Arduino.h>

#include "Config.h"

#ifdef ENABLE_SKULPTSYNTH

#ifdef ENABLE_SKULPTSYNTH_USB
    #include "behaviours/behaviour_base_usb.h"
    #include "usb/multi_usb_handlers.h"
    #define SkulptDeviceBehaviourBase DeviceBehaviourUSB
#elif defined(ENABLE_SKULPTSYNTH_SERIAL)
    #include "behaviours/behaviour_base_serial.h"
    #define SkulptDeviceBehaviourBase DeviceBehaviourSerialBase
#endif
#include "behaviours/behaviour_clocked.h"
#include "behaviours/behaviour_modwheelreceiver.h"
#include "project.h"
#include "clock.h"

#include "parameters/MIDICCParameter.h"

#ifdef ENABLE_PARAMETERS
    #include "session/lane_knobs.h"
    #include "session/parameter_knob.h"
    #include "session/note_limit_knobs.h"
#endif

//void skulptsynth_control_change(uint8_t inChannel, uint8_t inNumber, uint8_t inValue);
//void skulptsynth_note_on(uint8_t inChannel, uint8_t inNumber, uint8_t inVelocity);
//void skulptsynth_note_off(uint8_t inChannel, uint8_t inNumber, uint8_t inVelocity);

// customised parameter control widget for the Spread parameter that shows the equivalent value
class SkulptSynthSpreadParameter : virtual public MIDICCParameter<> {
    public:
        SkulptSynthSpreadParameter (const char *label, DeviceBehaviourUltimateBase *target) 
            : MIDICCParameter<>(label, target, (byte)20, (byte)1) {
        }

        virtual const char* parseFormattedDataType(byte value) override {
            static char fmt[MENU_C_MAX] = "              ";
            switch (value) {
                case 0 ... 63:
                    snprintf(fmt, MENU_C_MAX, "%-3i", value); break;
                case 64 ... 70:
                    return "Maj";
                case 71 ... 77:
                    return "Min";
                case 78 ... 84:
                    return "M6";
                case 85 ... 91:
                    return "Su4";
                case 92 ... 98:
                    return "5th";
                case 99 ... 105:
                    return "5tO";
                case 106 ... 112:
                    return "O++";
                case 113 ... 119:
                    return "O+-";
                case 120 ... 127:
                    return "O--";
            }
            return fmt;
            //return "??";
        };
};


class SkulptSynthOsc1Parameter : virtual public MIDICCParameter<> {
    public:
        SkulptSynthOsc1Parameter (const char *label, DeviceBehaviourUltimateBase *target, byte cc_number, byte channel = 1) 
            : MIDICCParameter<>(label, target, (byte)cc_number, (byte)channel) {
        }

        virtual const char* parseFormattedDataType(byte value) override {
            //static char fmt[MENU_C_MAX] = "              ";
            switch (value) {
                case 0 ... 21:
                    return "Sin";
                case 22 ... 42:
                    return "Tri";
                case 43 ... 63:
                    return "Saw";
                case 64 ... 127:
                    return "PWM";
            }
            return "n/a";
            //return "??";
        };
};

class SkulptSynthOsc2Parameter : virtual public MIDICCParameter<> {
    public:
        SkulptSynthOsc2Parameter (const char *label, DeviceBehaviourUltimateBase *target, byte cc_number, byte channel = 1) 
            : MIDICCParameter<>(label, target, (byte)cc_number, (byte)channel) {
        }

        virtual const char* parseFormattedDataType(byte value) override {
            //static char fmt[MENU_C_MAX] = "              ";
            switch (value) {
                case 0 ... 21:
                    return "Sin";
                case 22 ... 42:
                    return "Tri";
                case 43 ... 63:
                    return "Saw";
                case 64 ... 85:
                    return "Sqr";
                case 86 ... 127:
                    return "Nse";
            }
            return "n/a";
            //return "??";
        };
};

class SkulptSynthVoiceModeParameter : virtual public MIDICCParameter<> {
    public:
        SkulptSynthVoiceModeParameter (const char *label, DeviceBehaviourUltimateBase *target) 
            : MIDICCParameter<>(label, target, (byte)9, (byte)1) {
        }

        virtual const char* parseFormattedDataType(byte value) override {
            static char fmt[MENU_C_MAX] = "              ";
            switch (value) {
                case 0 ... 42:
                    return "Mono";
                case 43 ... 85:
                    return "Duo";
                case 86 ... 127:
                    return "Poly";
            }
            return fmt;
            //return "??";
        };
};

class SkulptSynthOnOffParameter : virtual public MIDICCParameter<> {
    public:
        SkulptSynthOnOffParameter (const char *label, DeviceBehaviourUltimateBase *target, byte cc_number) 
            : MIDICCParameter<>(label, target, (byte)cc_number, (byte)1) {
        }

        virtual const char* parseFormattedDataType(byte value) override {
            static char fmt[MENU_C_MAX] = "              ";
            switch (value) {
                case 0 ... 63:
                    return "Off";
                case 64 ... 127:
                    return "On";
            }
            return fmt;
            //return "??";
        };
};

class SkulptSynthCenteredParameter : virtual public MIDICCParameter<> {
    public:
        SkulptSynthCenteredParameter (const char *label, DeviceBehaviourUltimateBase *target, byte cc_number) 
            : MIDICCParameter<>(label, target, (byte)cc_number, (byte)1) {
        }

        virtual const char* parseFormattedDataType(byte value) override {
            static char fmt[MENU_C_MAX] = "              ";
            snprintf(fmt, 8, "%3i", value - 63);
            return fmt;
        };
};


// todo: some generic MIDICC types:-
//      on / offs with configurable threshold
//      full left / full right kinda things for osc mix    

// TODO:- LFO1 Rate = CC 36 
/*NO SYNC: 0-127 = 0.02Hz - 32Hz
SYNC: 0-7 = 1/16 / 8-15 = 1/8 / 16-23 = 3/16 / 24-31 = 1/4 /
32-39 = 3/8 / 40-47 = 1/2 / 48-55 = 3/4 / 56-63 = 1 / 64-71 = 3/2
/ 72-79 = 2 / 80-87 = 3 / 88-95 = 4 / 96-103 = 6 /104-111 = 8 /
112-119 = 12 / 120-127 = 16*/

// LFO2 Rate = CC 47
/* CC 47 NO SYNC: 0-63 = 0-32Hz Free / 64-71 Root/8 / 72-79 Root/4 /
80-87 Root/2 / 88-95 Root / 96-103 Root*1.5 /104-111 Root*2 /
112-119 Root*2.5 / 120-127 Root*3
SYNC: 0-7 = 1/16 / 8-15 = 1/8 / 16-23 =1/4 / 24-31 =1/2 / 32-39
= 1 / 40-47 = 5/4 / 48-55 =2 / 56-63 = 4 (Cycles per beat)*/

//TODO:- LFO1 Shape CC 39 / LFO2 Shape CC 50
/* 0-32 Sine to Triangle / 33-64 - Triangle to Sawtooth / 65-96 -
Sawtooth to Square / 97-127 - Square to Sample and Hold*/

class DeviceBehaviour_SkulptSynth 
    : virtual public SkulptDeviceBehaviourBase, virtual public ClockedBehaviour, virtual public ModwheelReceiver,
      virtual public SHDynamic<24, 24> 
    {
    //using ClockedBehaviour::DeviceBehaviourUltimateBase;
    using ClockedBehaviour::DeviceBehaviourUltimateBase::parameters;
    
    public:
        #ifdef ENABLE_SKULPTSYNTH_USB
            uint16_t vid = 0x04D8, pid = 0xEEFE;
            virtual uint32_t get_packed_id() override { return (this->vid<<16 | this->pid); }
        #endif

        DeviceBehaviour_SkulptSynth() : SkulptDeviceBehaviourBase() {
            this->setClockEnabled(false);
            this->setLowestNote(3 * 12); // C3
            this->setLowestNoteMode(NOTE_LIMIT_MODE::TRANSPOSE);
            this->setHighestNoteMode(NOTE_LIMIT_MODE::TRANSPOSE);
        }

        virtual const char *get_label() override {
            return "SkulptSynth";
        }
        // Session: can go on a lane (session/session_lanes.h)
        virtual LaneRole get_lane_role() override {
            return LaneRole::Destination;
        }
        virtual bool transmits_midi_notes() { return true; }
        virtual bool supports_note_limits() { return true; }
        virtual PitchBendSupport get_pitch_bend_support() const override {
            #if defined(ENABLE_ADVANCED_PITCHBEND) && defined(ENABLE_PARAMETERS)
                return PitchBendSupport::MODULATED;
            #else
                return PitchBendSupport::PASSTHRU;
            #endif
        }

        virtual void setup_saveable_settings() override {
            DeviceBehaviourUltimateBase::setup_saveable_settings();
            // ClockedBehaviour and ModwheelReceiver have no saveable settings of their own
            register_setting(new VarSetting<bool>(
                "Clock Enabled", "Clock",
                &this->clock_enabled
            ), SL_SCOPE_SCENE);
        }

        

        /*virtual void setup_callbacks() override {
            //behaviour_apcmini = this;
            //this->device->setHandleControlChange(skulptsynth_control_change);
            //this->device->setHandleNoteOn(skulptsynth_note_on);
            //this->device->setHandleNoteOff(skulptsynth_note_off);
            Serial.println(F("DeviceBehaviour_SkulptSynth#setup_callbacks()")); Serial_flush();
        };*/

        /*virtual void init() override {
            Serial.println("DeviceBehaviour_SkulptSynth#init()"); Serial_flush();
            started = false;
        }*/

        /*virtual void read() { Serial.println("SkulptSynth#read"); };
        virtual void send_clock(uint32_t ticks) { Serial.println("SkulptSynth#send_clock"); };
        virtual void loop(uint32_t ticks) { Serial.println("SkulptSynth#loop");};
        virtual void on_tick(uint32_t ticks) {Serial.println("SkulptSynth#on_tick");};
        virtual void on_restart() {Serial.println("SkulptSynth#on_restart");};
        virtual void receive_note_on(uint8_t inChannel, uint8_t inNumber, uint8_t inVelocity) { Serial.println("SkulptSynth#receive_note_on"); };
        virtual void note_off(uint8_t inChannel, uint8_t inNumber, uint8_t inVelocity) { Serial.println("SkulptSynth#note_off"); };
        virtual void receive_control_change (uint8_t inChannel, uint8_t inNumber, uint8_t inValue) { Serial.println("SkulptSynth#receive_control_change");};*/

        virtual void sendControlChange(byte cc_number, byte value, byte channel = 0) override {
            //if (this->debug) Serial.printf(F("%s#sendControlChange(cc=%i, value=%i, channel=%i)\n"), this->get_label(), cc_number, value, channel);
            // if we receive a value from another device, then update the proxy parameter, which will handle the actual sending
            // if modwheel should handle this event, handle it and return early
            if (ModwheelReceiver::process(cc_number, value, channel)) 
                return;

            DeviceBehaviourUltimateBase::sendControlChange(cc_number, value, channel);
        }

        bool already_initialised = false;
        FLASHMEM virtual ParameterList *initialise_parameters() override {
            Serial_printf(F("DeviceBehaviour_SkulptSynth#initialise_parameters()..."));
            if (already_initialised)
                return this->parameters;

            already_initialised = true;

            SkulptDeviceBehaviourBase::initialise_parameters();
            ClockedBehaviour::initialise_parameters();
            ModwheelReceiver::initialise_parameters();

            // todo: read these from a configuration file
            // todo: add the rest of the available parameters from https://midi.guide/d/modal/skulpt/

            parameters->add(new MIDICCParameter<>("Glide",         this,   (byte)5,    (byte)1));
            parameters->add(new MIDICCParameter<>("Distortion",    this,   (byte)12,   (byte)1));
            parameters->add(new MIDICCParameter<>("Delay Dry/Wet", this,   (byte)13,   (byte)1));
            parameters->add(new MIDICCParameter<>("Delay Time",    this,   (byte)14,   (byte)1));
            parameters->add(new MIDICCParameter<>("Delay Feedback",this,   (byte)15,   (byte)1));

            parameters->add(new SkulptSynthOsc1Parameter("Osc 1 Wave",    this,   (byte)16,   (byte)1));
            parameters->add(new SkulptSynthOsc2Parameter("Osc 2 Wave",    this,   (byte)17,   (byte)1));
            parameters->add(new MIDICCParameter<>("Osc Mix",       this,   (byte)18,   (byte)1));

            parameters->add(new MIDICCParameter<>("Osc Morph",     this,   (byte)33,   (byte)1));
            parameters->add(new MIDICCParameter<>("Filter Cutoff", this,   (byte)34,   (byte)1));
            parameters->add(new MIDICCParameter<>("Filter Reso",   this,   (byte)35,   (byte)1));

            parameters->add(new MIDICCParameter<>("FM amt",        this,   (byte)19,   (byte)1));
            parameters->add(new SkulptSynthSpreadParameter((char*)"Spread",        this)); //,   (byte)20,   (byte)1));
            parameters->add(new SkulptSynthOnOffParameter("Chord mode", this, 21));

            parameters->add(new SkulptSynthVoiceModeParameter("Voice Mode", this));
            parameters->add(new SkulptSynthOnOffParameter("Ring mod", this, 53));
            parameters->add(new SkulptSynthOnOffParameter("Delay sync", this, 55));

            parameters->add(new SkulptSynthCenteredParameter("Velo depth", this, 62));
            parameters->add(new SkulptSynthCenteredParameter("Note depth", this, 63));
            parameters->add(new SkulptSynthOnOffParameter("Sustain pedal", this, 64));
            parameters->add(new SkulptSynthCenteredParameter("Aft depth", this, 65));

            Serial_printf(F("Finished initialise_parameters() in %s\n"), this->get_label());

            return parameters;
        }

        #ifdef ENABLE_PARAMETERS
            // Session device-knob pages (see docs/session-knobs.md). Each knob edits a Parameter's base
            // value, so a clip on this lane keeps them as a patch. To add a Parameter, put its label in
            // a free slot in lane_knob_spec().
            //   Tone:   Cut · Res · Mix · Mrph  /  FM · Dist · Glid · Sprd
            //   FX:     DTim · DFb · DWet · Ring  /  Velo · Aft · Note · Sync
            //   Voice:  Osc1 · Osc2 · Voic · Chrd  /  Low · High · Mode · -   (note limits)
            // Nothing here generates material, so freezing the lane holds none of these.
            static constexpr uint8_t lane_knob_page_count = 3;
            static constexpr uint8_t note_limit_page = 2;      // its bottom row is the note-limit knobs

            virtual uint8_t get_lane_knob_page_count() override {
                return lane_knob_page_count;
            }

            virtual bool get_lane_knob_page(uint8_t index, LaneKnobPage &page) override {
                if (index >= lane_knob_page_count)
                    return false;
                this->build_lane_knobs();
                page = LaneKnobPage();
                page.name = lane_knob_page_name(index);
                for (uint8_t slot = 0; slot < LaneKnobPage::knob_count; ++slot) {
                    ParameterKnob *knob = this->lane_knobs[index][slot];
                    if (knob == nullptr)
                        continue;
                    const LaneKnobSpec &spec = lane_knob_spec(index, slot);
                    page.knobs[slot] = LaneKnob(knob, knob, spec.short_label, spec.centred);
                    page.knobs[slot].frozen_with_lane = false;
                }
                if (index == note_limit_page)
                    this->note_limit_knobs.place(&page.knobs[LaneKnobPage::knobs_per_row]);
                return true;
            }

        private:
            struct LaneKnobSpec {
                const char *parameter;      // the Parameter's label; nullptr = nothing here
                const char *short_label;
                bool centred;
            };
            static const char *lane_knob_page_name(uint8_t index) {
                static const char *const names[lane_knob_page_count] = { "Tone", "FX", "Voice" };
                return names[index];
            }

            static const LaneKnobSpec &lane_knob_spec(uint8_t index, uint8_t slot) {
                static const LaneKnobSpec layout[lane_knob_page_count][LaneKnobPage::knob_count] = {
                    {
                        { "Filter Cutoff", "Cut", false },
                        { "Filter Reso", "Res", false },
                        { "Osc Mix", "Mix", false },
                        { "Osc Morph", "Mrph", false },
                        { "FM amt", "FM", false },
                        { "Distortion", "Dist", false },
                        { "Glide", "Glid", false },
                        { "Spread", "Sprd", false }
                    },
                    {
                        { "Delay Time", "DTim", false },
                        { "Delay Feedback", "DFb", false },
                        { "Delay Dry/Wet", "DWet", false },
                        { "Ring mod", "Ring", false },
                        { "Velo depth", "Velo", true },
                        { "Aft depth", "Aft", true },
                        { "Note depth", "Note", true },
                        { "Delay sync", "Sync", false }
                    },
                    {
                        { "Osc 1 Wave", "Osc1", false },
                        { "Osc 2 Wave", "Osc2", false },
                        { "Voice Mode", "Voic", false },
                        { "Chord mode", "Chrd", false },
                        { nullptr, nullptr, false },
                        { nullptr, nullptr, false },
                        { nullptr, nullptr, false },
                        { nullptr, nullptr, false }
                    }
                };
                return layout[index][slot];
            }

            ParameterKnob *lane_knobs[lane_knob_page_count][LaneKnobPage::knob_count] = {};
            NoteLimitKnobs note_limit_knobs;
            bool lane_knobs_built = false;

            // Parameters exist once setup is done, so the knobs are made on first use.
            void build_lane_knobs() {
                if (this->lane_knobs_built)
                    return;
                this->lane_knobs_built = true;

                const char *owner = this->get_label();
                ParameterList *parameters = this->get_parameters();
                this->note_limit_knobs.build(this, parameters, owner);
                for (uint8_t index = 0; index < lane_knob_page_count; ++index) {
                    for (uint8_t slot = 0; slot < LaneKnobPage::knob_count; ++slot) {
                        const LaneKnobSpec &spec = lane_knob_spec(index, slot);
                        if (spec.parameter == nullptr)
                            continue;
                        FloatParameter *parameter = find_parameter(parameters, spec.parameter);
                        if (parameter == nullptr)
                            continue;
                        this->lane_knobs[index][slot] = new ParameterKnob(
                            parameter,
                            parameter->label,
                            owner,
                            whole_number_step(parameter)
                        );
                    }
                }
            }

        public:
        #endif

        #ifdef ENABLE_SCREEN
            virtual MenuItemList *make_menu_items() override {
                MenuItemList *menuitems = SkulptDeviceBehaviourBase::make_menu_items();
                
                ClockedBehaviour::make_menu_items();
                ModwheelReceiver::make_menu_items();

                menuitems->add(new LambdaToggleControl("Clock Enabled", 
                    [this](bool v) -> void { 
                        this->clock_enabled = v; 
                        if (!isClockEnabled())
                            this->sendRealTime((uint8_t)(midi::Stop));
                        /*else
                            this->sendRealTime((uint8_t)(midi::Start));*/
                    },
                    [this]() -> bool { return this->clock_enabled; }
                ));

                return menuitems;
            }
        #endif
};

//void skulptsynth_setOutputWrapper(MIDIOutputWrapper *);
extern DeviceBehaviour_SkulptSynth *behaviour_skulptsynth;

#endif