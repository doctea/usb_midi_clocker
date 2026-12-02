#include "Config.h"
#include "cv_output.h"

#ifdef ENABLE_CV_OUTPUT
    #include "behaviours/behaviour_cvoutput.h"
#endif

#ifdef ENABLE_CV_OUTPUT
cvoutput_config_t cvoutput_configs[] = {
    /*#ifdef ENABLE_CV_OUTPUT_1
        { ENABLE_CV_OUTPUT, ENABLE_CV_OUTPUT_EXTENDED_ADDRESS, ENABLE_CV_OUTPUT_1_GATE_BANK, ENABLE_CV_OUTPUT_1_GATE_BANK_OFFSET, ENABLE_CV_OUTPUT_CALIBRATION_INPUT_NAMES },
    #endif
    #ifdef ENABLE_CV_OUTPUT_2
        { ENABLE_CV_OUTPUT_2, ENABLE_CV_OUTPUT_2_EXTENDED_ADDRESS, ENABLE_CV_OUTPUT_2_GATE_BANK, ENABLE_CV_OUTPUT_2_GATE_BANK_OFFSET, ENABLE_CV_OUTPUT_2_CALIBRATION_INPUT_NAMES },
    #endif
    #ifdef ENABLE_CV_OUTPUT_3
        { ENABLE_CV_OUTPUT_3, ENABLE_CV_OUTPUT_3_EXTENDED_ADDRESS, ENABLE_CV_OUTPUT_3_GATE_BANK, ENABLE_CV_OUTPUT_2_GATE_BANK_OFFSET, ENABLE_CV_OUTPUT_3_CALIBRATION_INPUT_NAMES } }
    #endif*/
    #ifdef CONFIG_CV_OUTPUT_1
        CONFIG_CV_OUTPUT_1,
    #endif
    #ifdef CONFIG_CV_OUTPUT_2
        CONFIG_CV_OUTPUT_2,
    #endif
    #ifdef CONFIG_CV_OUTPUT_3
        CONFIG_CV_OUTPUT_3
    #endif
};

unsigned int cvoutput_configs_size = sizeof(cvoutput_configs)/sizeof(cvoutput_config_t);
#endif

#ifdef ENABLE_CV_OUTPUT
    // restore an output to its current modulated value, the same way CVOutputParameter does when it is unlocked
    static void rewrite_cv_output(CVOutputParameter<DAC8574> *output) {
        if (output == nullptr || output->is_output_locked())
            return;
        output->setTargetValueFromNormal(output->getCurrentNormalValue() + output->get_modulation_value(), true);
        output->process_pending();
    }

    void rewrite_cv_outputs() {
        for (unsigned int i = 0; i < cvoutput_configs_size; i++) {
            DeviceBehaviour_CVOutput<DAC8574> *behaviour = cvoutput_configs[i].behaviour;
            if (behaviour == nullptr)
                continue;
            for (int8_t channel = 0; channel < behaviour->channel_count; channel++)
                rewrite_cv_output(behaviour->outputs[channel]);
        }
    }

    void strobe_cv_outputs(uint8_t passes, uint16_t step_ms) {
        for (uint8_t pass = 0; pass < passes; pass++) {
            for (unsigned int i = 0; i < cvoutput_configs_size; i++) {
                DeviceBehaviour_CVOutput<DAC8574> *behaviour = cvoutput_configs[i].behaviour;
                if (behaviour == nullptr)
                    continue;
                for (int8_t channel = 0; channel < behaviour->channel_count; channel++) {
                    CVOutputParameter<DAC8574> *output = behaviour->outputs[channel];
                    if (output == nullptr || output->target == nullptr || output->is_output_locked())
                        continue;
                    const float voltage = pass % 2 ? output->maximumDataLimit : output->minimumDataLimit;
                    output->target->write(output->dac_channel, output->get_dac_value_for_voltage(voltage));
                    delay(step_ms);
                }
            }
        }
        rewrite_cv_outputs();
    }
#endif
