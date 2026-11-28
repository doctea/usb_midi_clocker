#include <Arduino.h>

#include "Config.h"

#ifdef ENABLE_SCREEN
    #include "menu.h"
#endif
#include "parameters/Parameter.h"
#include "parameters/FunctionParameter.h"
#include <LinkedList.h>

#include "parameters/MIDICCParameter.h"

#include "Wire.h"

#ifdef ENABLE_CV_INPUT
    #include "parameter_inputs/VoltageParameterInput.h"
    #include "voltage_sources/ADS24vVoltageSource.h"
#endif

#ifdef ENABLE_SCREEN
    #include "mymenu_items/ParameterMenuItems.h"
#endif

#include "ParameterManager.h"

//#define MAX_INPUT_VOLTAGE_24V 10.0

//FLASHMEM 
void setup_cv_input();
//FLASHMEM
void setup_parameter_inputs();
void setup_parameters();
#ifdef ENABLE_SCREEN
void setup_parameter_menu();
#endif

#if defined(ENABLE_CV_OUTPUT) && defined(ENABLE_CV_INPUT)
    void setup_cv_output_parameter_inputs();
#endif

// print the latest ParameterManager i2c probe results for this role to serial, message log and optionally screen
void report_i2c_probe(I2CProbeRole role, bool to_screen = true);

#ifdef ENABLE_CV_INPUT
    // take fresh readings from every CV input voltage source and print them to serial
    void report_cv_input_readings(uint8_t samples = 5, uint16_t interval_ms = 20);
    // read every CV input once and add a one-line summary to serial, message log and optionally screen
    void report_cv_input_summary(bool to_screen = true);
#endif

#if defined(ENABLE_CV_INPUT) || defined(ENABLE_CV_OUTPUT)
    // reinitialise the I2C peripheral, re-send CV outputs and re-probe the CV devices
    void reset_i2c_bus();
#endif

extern ParameterManager *parameter_manager;