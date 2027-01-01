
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

#ifdef ENABLE_CV_OUTPUT
    #include "cv_output.h"
#endif

ParameterManager *parameter_manager = new ParameterManager();

void report_i2c_probe(I2CProbeRole role, bool to_screen) {
    char summary[MAX_MESSAGE_LENGTH];
    if (!parameter_manager->get_i2c_probe_table()->format_summary(role, summary, sizeof(summary)))
        return;
    Serial_println(summary);
    if (to_screen) {
        tft_print(summary);
        tft_print("\n");
    }
    messages_log_add(summary);
}

#ifdef ENABLE_CV_INPUT
    // find the name of the VoltageParameterInput ("A", "B"...) that reads this source, if inputs have been set up yet
    static const char *get_cv_input_name(VoltageSourceBase *source) {
        for (auto* input : *parameter_manager->available_inputs) {
            // only the VoltageParameterInputs created in setup_parameter_inputs() use the "ADCn" groups
            if (strncmp(input->group_name, "ADC", 3) != 0)
                continue;
            if (static_cast<VoltageParameterInput*>(input)->voltage_source == source)
                return input->name;
        }
        return nullptr;
    }

    void report_cv_input_readings(uint8_t samples, uint16_t interval_ms) {
        const unsigned int size = parameter_manager->voltage_sources->size();
        if (size == 0) {
            Serial_println("No CV input voltage sources configured");
            return;
        }

        Serial_printf("Reading %u CV input sources, %u samples, %ums apart:\n", size, samples, interval_ms);
        Serial_print("  sample");
        for (unsigned int i = 0; i < size; i++) {
            VoltageSourceBase *source = parameter_manager->voltage_sources->get(i);
            const char *name = get_cv_input_name(source);
            Serial_printf("\t%u/%s", i, name != nullptr ? name : "-");
        }
        Serial_println();

        for (uint8_t sample = 0; sample < samples; sample++) {
            Serial_printf("  %u", sample);
            for (unsigned int i = 0; i < size; i++)
                Serial_printf("\t%6.3f", parameter_manager->voltage_sources->get(i)->fetch_current_voltage());
            Serial_println();
            if (sample + 1 < samples)
                delay(interval_ms);
        }

        Serial_print("  last");
        for (unsigned int i = 0; i < size; i++)
            Serial_printf("\t%6.3f", parameter_manager->voltage_sources->get(i)->get_voltage());
        Serial_println("\t(last values used by modulation)");
    }

    void report_cv_input_summary(bool to_screen) {
        char summary[MAX_MESSAGE_LENGTH];
        int length = snprintf(summary, sizeof(summary), "CV in V:");
        const unsigned int size = parameter_manager->voltage_sources->size();
        for (unsigned int i = 0; i < size && length > 0 && (size_t)length < sizeof(summary); i++) {
            VoltageSourceBase *source = parameter_manager->voltage_sources->get(i);
            const char *name = get_cv_input_name(source);
            const float voltage = source->fetch_current_voltage();
            if (name != nullptr)
                length += snprintf(summary + length, sizeof(summary) - length, " %s=%.2f", name, voltage);
            else
                length += snprintf(summary + length, sizeof(summary) - length, " %u=%.2f", i, voltage);
        }
        if (size == 0)
            snprintf(summary, sizeof(summary), "CV in V: no sources");

        Serial_println(summary);
        if (to_screen) {
            tft_print(summary);
            tft_print("\n");
        }
        messages_log_add(summary);
    }
#endif

#if defined(ENABLE_CV_INPUT) || defined(ENABLE_CV_OUTPUT)
    #if defined(PIN_WIRE_SDA) && defined(PIN_WIRE_SCL) && defined(OUTPUT_OPENDRAIN)
        // clock out a device that is holding SDA low mid-transfer, then send a STOP
        static void recover_i2c_bus(uint8_t sda_pin, uint8_t scl_pin) {
            pinMode(sda_pin, INPUT_PULLUP);
            pinMode(scl_pin, INPUT_PULLUP);
            delayMicroseconds(10);
            const bool sda_high = digitalRead(sda_pin) == HIGH;
            const bool scl_high = digitalRead(scl_pin) == HIGH;
            Serial_printf("I2C lines before reset: SDA %s, SCL %s\n", sda_high ? "high" : "LOW", scl_high ? "high" : "LOW");
            if (sda_high && scl_high)
                return;

            digitalWrite(scl_pin, HIGH);
            pinMode(scl_pin, OUTPUT_OPENDRAIN);
            uint8_t clocks = 0;
            while (clocks < 9 && digitalRead(sda_pin) == LOW) {
                digitalWrite(scl_pin, LOW);
                delayMicroseconds(5);
                digitalWrite(scl_pin, HIGH);
                delayMicroseconds(5);
                clocks++;
            }

            // STOP condition: SDA rises while SCL is high
            digitalWrite(scl_pin, LOW);
            digitalWrite(sda_pin, LOW);
            pinMode(sda_pin, OUTPUT_OPENDRAIN);
            delayMicroseconds(5);
            digitalWrite(scl_pin, HIGH);
            delayMicroseconds(5);
            digitalWrite(sda_pin, HIGH);
            delayMicroseconds(5);

            pinMode(sda_pin, INPUT_PULLUP);
            pinMode(scl_pin, INPUT_PULLUP);
            delayMicroseconds(10);
            Serial_printf("I2C lines after %u recovery clocks: SDA %s, SCL %s\n", clocks,
                digitalRead(sda_pin) == HIGH ? "high" : "LOW", digitalRead(scl_pin) == HIGH ? "high" : "LOW");
        }
    #endif

    void reset_i2c_bus() {
        Serial_println("Resetting I2C bus..");
        Wire.end();
        #if defined(PIN_WIRE_SDA) && defined(PIN_WIRE_SCL) && defined(OUTPUT_OPENDRAIN)
            recover_i2c_bus(PIN_WIRE_SDA, PIN_WIRE_SCL);
        #endif
        Wire.begin();

        #ifdef ENABLE_CV_OUTPUT
            rewrite_cv_outputs();
        #endif
        #ifdef ENABLE_CV_INPUT
            parameter_manager->probe_i2c_devices(I2CProbeRole::CVInput);
            report_i2c_probe(I2CProbeRole::CVInput, false);
        #endif
        #ifdef ENABLE_CV_OUTPUT
            parameter_manager->probe_i2c_devices(I2CProbeRole::CVOutput);
            report_i2c_probe(I2CProbeRole::CVOutput, false);
        #endif
        Serial_println("I2C bus reset done.");
    }
#endif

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

    #ifdef ENABLE_CV_INPUT
        parameter_manager->probe_i2c_devices(I2CProbeRole::CVInput);
        report_i2c_probe(I2CProbeRole::CVInput);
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