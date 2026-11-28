#pragma once

#include "Config.h"

#if defined(ENABLE_CV_OUTPUT) || defined(ENABLE_CV_OUTPUT_2) || defined(ENABLE_CV_OUTPUT_3) || defined(ENABLE_CV_OUTPUT_4) 
    #if __has_include("DAC8574.h")
        #include "DAC8574.h"
    #endif

    #include "parameters/calibration.h"

    #include "interfaces/interfaces.h"

    template<class DACClass>
    class DeviceBehaviour_CVOutput;

    #include "parameters/CVOutputParameterBase.h"  // provides cv_channel_range_t and CV_ALL_* macros

    struct cvoutput_config_t {
        uint8_t address;
        uint8_t dac_extended_address;
        GATEBANKS gate_bank;
        int8_t gate_offset;
        const char *calibration_input_names[4];
        cv_channel_range_t channels[4] = CV_ALL_UNIPOLAR;  // per-channel voltage range; mix freely, e.g. {{0,10},{-5,5},{0,10},{-5,5}}
        DeviceBehaviour_CVOutput<DAC8574> *behaviour = nullptr;
    };

    extern cvoutput_config_t cvoutput_configs[];
    extern unsigned int cvoutput_configs_size;

    // sweep every CV output channel between its minimum and maximum voltage, then restore the current values
    void strobe_cv_outputs(uint8_t passes = 5, uint16_t step_ms = 20);
    // re-send every unlocked CV output channel's current value to its DAC, eg after an I2C bus reset
    void rewrite_cv_outputs();

#endif