
#include "Config.h"

#include "cv_input.h"

#include "ParameterManager.h"
#ifdef ENABLE_SCREEN
    #include "colours.h"
    #include "submenuitem.h"
#endif

#ifdef ENABLE_CV_INPUT
    #include "devices/ADCPimoroni24v.h"
#endif

#ifdef ENABLE_SHUFFLE
    #include "sequencer/shuffle.h"
#endif

#include "behaviours/behaviour_base.h"
#include "behaviours/behaviour_craftsynth.h"
#include "behaviours/behaviour_manager.h"

#include "parameter_inputs/VirtualParameterInput.h"
#include "parameter_inputs/BarLockParameterInputs.h"
#include "parameter_inputs/MixerParameterInput.h"

ParameterManager *parameter_manager = new ParameterManager();

// initialise the voltage-reading hardware/libraries and the ParameterManager
//FLASHMEM
void setup_cv_input() {
    //Serial.println("setup_cv_input...");
    tft_print("...setup_cv_input...\n");

    parameter_manager->init();
    #ifdef ENABLE_CV_INPUT
        Wire.begin();
        tft_print("...adding ADCPimoroni24v #1!\n");
        parameter_manager->addADCDevice(new ADCPimoroni24v(ENABLE_CV_INPUT, &Wire, 5.0));
    #endif
    #ifdef ENABLE_CV_INPUT_2
        tft_print("...adding ADCPimoroni24v #2!\n");
        parameter_manager->addADCDevice(new ADCPimoroni24v(ENABLE_CV_INPUT_2, &Wire, 5.0));
    #endif

    parameter_manager->auto_init_devices();

    tft_print("..done setup_cv_input\n");
}

// initialise the input voltage ParameterInputs that can be mapped to Parameters
//FLASHMEM 
void setup_parameter_inputs() {

    //Serial.println(F("==== begin setup_parameters ====")); Serial_flush();
    //tft_print("..setup_parameters...");

    int8_t used_sources = 0;

    // initialise the voltage source inputs
    // todo: improve this bit, maybe name the voltage sources?
    #ifdef ENABLE_CV_INPUT
        tft_print("...adding VoltageParameterInputs for ADC1 CV source!\n");
        #ifndef ENABLE_CV_INPUT_ORDER
            #define ENABLE_CV_INPUT_ORDER {0,1,2} 
        #endif
        {
        int8_t input_orders[3] = ENABLE_CV_INPUT_ORDER;
        VoltageParameterInput *vpi1 = new VoltageParameterInput((char*)"A", "ADC1", parameter_manager->voltage_sources->get(input_orders[0]+used_sources));
        VoltageParameterInput *vpi2 = new VoltageParameterInput((char*)"B", "ADC1", parameter_manager->voltage_sources->get(input_orders[1]+used_sources));
        VoltageParameterInput *vpi3 = new VoltageParameterInput((char*)"C", "ADC1", parameter_manager->voltage_sources->get(input_orders[2]+used_sources));
        //vpi3->input_type = UNIPOLAR;

        // tell the parameter manager about them
        parameter_manager->addInput(vpi1);
        parameter_manager->addInput(vpi2);
        parameter_manager->addInput(vpi3);

        used_sources += 3;
        }
    #endif

    #ifdef ENABLE_CV_INPUT_2
        tft_print("...adding VoltageParameterInputs for ADC2 CV source!\n");
        #ifndef ENABLE_CV_INPUT_2_ORDER
            #define ENABLE_CV_INPUT_2_ORDER {0,1,2}
        #endif
        {
        int8_t input_orders[3] = ENABLE_CV_INPUT_2_ORDER;
        VoltageParameterInput *vpi4 = new VoltageParameterInput((char*)"D", "ADC2", parameter_manager->voltage_sources->get(input_orders[0]+used_sources));
        VoltageParameterInput *vpi5 = new VoltageParameterInput((char*)"E", "ADC2", parameter_manager->voltage_sources->get(input_orders[1]+used_sources));
        VoltageParameterInput *vpi6 = new VoltageParameterInput((char*)"F", "ADC2", parameter_manager->voltage_sources->get(input_orders[2]+used_sources));
        //vpi3->input_type = UNIPOLAR;

        // tell the parameter manager about them
        parameter_manager->addInput(vpi4);
        parameter_manager->addInput(vpi5);
        parameter_manager->addInput(vpi6);

        used_sources += 3;
        }
    #endif

    VirtualParameterInput *virtpi1 = makeVirtualParameterInput((char*)"LFO sync", "LFOs", LFO_LOCKED);
    VirtualParameterInput *virtpi2 = makeVirtualParameterInput((char*)"LFO free", "LFOs", LFO_FREE);
    VirtualParameterInput *virtpi3 = makeVirtualParameterInput((char*)"Random",   "LFOs", RAND);
    parameter_manager->addInput(virtpi1);
    parameter_manager->addInput(virtpi2);
    parameter_manager->addInput(virtpi3);

    #ifdef ENABLE_EXTENDED_VIRTUAL_INPUTS
        #define EXTENDED_VIRTUALS_AS_LIGHTWEIGHT false
        // Additional random sources at different S&H rates (lightweight = no display/controls)
        parameter_manager->addInput(makeVirtualParameterInput((char*)"Rand step",   "Rands", RAND, 4.0f, 0.0f, TICKS_PER_STEP,          EXTENDED_VIRTUALS_AS_LIGHTWEIGHT));
        parameter_manager->addInput(makeVirtualParameterInput((char*)"Rand beat",   "Rands", RAND, 4.0f, 0.0f, PPQN,                    EXTENDED_VIRTUALS_AS_LIGHTWEIGHT));
        parameter_manager->addInput(makeVirtualParameterInput((char*)"Rand bar",    "Rands", RAND, 4.0f, 0.0f, PPQN*BEATS_PER_BAR,      EXTENDED_VIRTUALS_AS_LIGHTWEIGHT));
        parameter_manager->addInput(makeVirtualParameterInput((char*)"Rand 2bar",   "Rands", RAND, 4.0f, 0.0f, PPQN*BEATS_PER_BAR*2,    EXTENDED_VIRTUALS_AS_LIGHTWEIGHT));
        parameter_manager->addInput(makeVirtualParameterInput((char*)"Rand phrase", "Rands", RAND, 4.0f, 0.0f, PPQN*BEATS_PER_PHRASE,   EXTENDED_VIRTUALS_AS_LIGHTWEIGHT));
        parameter_manager->addInput(makeVirtualParameterInput((char*)"Rand 2xPhrase", "Rands", RAND, 4.0f, 0.0f, PPQN*BEATS_PER_PHRASE*2, EXTENDED_VIRTUALS_AS_LIGHTWEIGHT));
        // Additional LFO sources at different speeds
        parameter_manager->addInput(makeVirtualParameterInput((char*)"LFO 1bar",    "E-LFOs", LFO_LOCKED, 1.0f,  0.0f, 0, EXTENDED_VIRTUALS_AS_LIGHTWEIGHT));
        parameter_manager->addInput(makeVirtualParameterInput((char*)"LFO 2bar",    "E-LFOs", LFO_LOCKED, 2.0f,  0.0f, 0, EXTENDED_VIRTUALS_AS_LIGHTWEIGHT));
        parameter_manager->addInput(makeVirtualParameterInput((char*)"LFO Phrase",  "E-LFOs", LFO_LOCKED, 4.0f,  0.0f, 0, EXTENDED_VIRTUALS_AS_LIGHTWEIGHT));
        parameter_manager->addInput(makeVirtualParameterInput((char*)"LFO 2xPhrase","E-LFOs", LFO_LOCKED, 8.0f,  0.0f, 0, EXTENDED_VIRTUALS_AS_LIGHTWEIGHT));
        parameter_manager->addInput(makeVirtualParameterInput((char*)"LFO 4xPhrase","E-LFOs", LFO_LOCKED, 16.0f, 0.0f, 0, EXTENDED_VIRTUALS_AS_LIGHTWEIGHT));
        // Additional free-running LFOs at different speeds (divisor: higher = slower)
        { auto *f = makeVirtualParameterInput((char*)"Free fast",  "E-LFOs", LFO_FREE, 4.0f, 0.0f, 0, EXTENDED_VIRTUALS_AS_LIGHTWEIGHT); f->free_sine_divisor =  33.0f; parameter_manager->addInput(f); }
        { auto *f = makeVirtualParameterInput((char*)"Free slow",  "E-LFOs", LFO_FREE, 4.0f, 0.0f, 0, EXTENDED_VIRTUALS_AS_LIGHTWEIGHT); f->free_sine_divisor = 300.0f; parameter_manager->addInput(f); }
        { auto *f = makeVirtualParameterInput((char*)"Free vSlow", "E-LFOs", LFO_FREE, 4.0f, 0.0f, 0, EXTENDED_VIRTUALS_AS_LIGHTWEIGHT); f->free_sine_divisor = 999.0f; parameter_manager->addInput(f); }
    #endif

    VirtualMixerParameterInput *mixerpi1 = new VirtualMixerParameterInput((char*)"Mix 1", "Mixers");
    VirtualMixerParameterInput *mixerpi2 = new VirtualMixerParameterInput((char*)"Mix 2", "Mixers");
    VirtualMixerParameterInput *mixerpi3 = new VirtualMixerParameterInput((char*)"Mix 3", "Mixers");
    parameter_manager->addInput(mixerpi1);
    parameter_manager->addInput(mixerpi2);
    parameter_manager->addInput(mixerpi3);

    BarLockParameterInput *barlock1 = new BarLockParameterInput((char*)"BarRise", BARLOCK_RISE_LOG);
    BarLockParameterInput *barlock2 = new BarLockParameterInput((char*)"BarFall", BARLOCK_FALL_EXP);
    BarLockParameterInput *barlock3 = new BarLockParameterInput((char*)"L-BRise", BARLOCK_LAST_BEAT_RISE);
    BarLockParameterInput *barlock4 = new BarLockParameterInput((char*)"L-BFall", BARLOCK_LAST_BEAT_FALL);
    BarLockParameterInput *barlock5 = new BarLockParameterInput((char*)"PhrRise", BARLOCK_PHRASE_RISE);
    BarLockParameterInput *barlock6 = new BarLockParameterInput((char*)"PhrFall", BARLOCK_PHRASE_FALL);
    parameter_manager->addInput(barlock1);
    parameter_manager->addInput(barlock2);
    parameter_manager->addInput(barlock3);
    parameter_manager->addInput(barlock4);
    parameter_manager->addInput(barlock5);
    parameter_manager->addInput(barlock6);

}

void setup_parameters() {
    // get the available target parameters
    // todo: dynamically pull them from other things that could have parameters available

    // add Parameters from registered Behaviours
    // todo: move this to the behaviour initialising!
    for (auto* b : *behaviour_manager->behaviours) {
        //Serial.printf("\tdoing addParameters for behaviour %i/%i\n", i+1, behaviour_manager->behaviours->size());
        if (b==nullptr) {
            //Serial.printf("\tbehaviour %i is nullptr!!\n", i);
            continue;
        } else {
            //Serial.printf("\tbehaviour %s\n", b->get_label());
        }
        parameter_manager->addParameters(b->get_parameters());
    }
    //Serial.println("finished allParameters.");

    #ifdef ENABLE_SHUFFLE
        shuffle_pattern_wrapper.getParameters();
    #endif

    #if defined(ENABLE_SCALES) && defined(ENABLE_PARAMETERS)
        if (conductor != nullptr) {
            parameter_manager->addParameters(conductor->get_parameters());
        }
    #endif

    //Serial.println("about to parameter_manager->setDefaultParameterConnections()..");
    parameter_manager->setDefaultParameterConnections();
}

#ifdef ENABLE_CV_OUTPUT
    // todo: move this to its own file out of cv_input.cpp?
    #include "behaviours/behaviour_cvoutput.h"

    void setup_cv_output_parameter_inputs() {
        // loop the cvoutput_configs and set the calibration parameter inputs
        for (size_t i = 0 ; i < cvoutput_configs_size ; i++) {
            cvoutput_config_t config = cvoutput_configs[i];
            DeviceBehaviour_CVOutput<DAC8574> *behaviour_cvoutput = cvoutput_configs[i].behaviour;
            behaviour_cvoutput->set_calibration_parameter_input(0, config.calibration_input_names[0]);
            behaviour_cvoutput->set_calibration_parameter_input(1, config.calibration_input_names[1]);
            behaviour_cvoutput->set_calibration_parameter_input(2, config.calibration_input_names[2]);
            behaviour_cvoutput->set_calibration_parameter_input(3, config.calibration_input_names[3]);
        }
    }
#endif

#ifdef ENABLE_SCREEN
// set up the menus to provide control over the ParameterInputs and VoltageSources
//FLASHMEM 
void setup_parameter_menu() {
    Serial_println(F("==== setup_parameter_menu starting ===="));
    Serial_println(F("Adding ParameterSelectorControls for available_inputs..."));
    // ask ParameterManager to add all the menu items for the ParameterInputs
    parameter_manager->addAllParameterInputMenuItems(menu);

    // ask ParameterManager to add all the menu items for the Voltage Sources
    parameter_manager->addAllVoltageSourceCalibrationMenuItems(menu, true);

    #ifdef ENABLE_CV_OUTPUT
        setup_cv_output_parameter_inputs();
        // ask ParameterManager to add all the menu items for the CVOutputs
        parameter_manager->addAllCVOutputCalibrationMenuItems(menu);
        // Oscillator tuning page
        parameter_manager->addOscillatorTuningMenuItems(menu);
    #endif

    //DirectNumberControl<int> *mixer_profile = new DirectNumberControl<int>("Mixer profiling", &parameter_manager->profile_update_mixers, parameter_manager->profile_update_mixers, (int)0, (int)1000000, nullptr);
    //menu->add(mixer_profile);

    Serial_println(F("setup_parameter_menu done =================="));
}
#endif