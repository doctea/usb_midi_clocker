// Desktop sim: make the <stdint.h> types the same C++ types as on the Teensy.
//
// The Teensy's ARM compiler and MinGW disagree on what some of these are:
//                      Teensy (ARM)      MinGW
//   int32_t            long              int
//   int_least32_t      long              int
//   int_fast8_t        int               signed char
//   int_fast16_t       int               short
// (and the unsigned versions the same way).
// The code has overload sets like f(int) / f(int32_t), and takes int_fast8_t* as int*,
// which only compile with the ARM definitions, so we follow ARM.
// `long` is 32 bits on Windows too, so int32_t keeps its size.
#ifndef DESKTOP_SIM_STDINT_H
#define DESKTOP_SIM_STDINT_H

#define int32_t desktop_mingw_int32_t
#define uint32_t desktop_mingw_uint32_t
#define int_least32_t desktop_mingw_int_least32_t
#define uint_least32_t desktop_mingw_uint_least32_t
#define int_fast8_t desktop_mingw_int_fast8_t
#define uint_fast8_t desktop_mingw_uint_fast8_t
#define int_fast16_t desktop_mingw_int_fast16_t
#define uint_fast16_t desktop_mingw_uint_fast16_t
#include_next <stdint.h>
#undef int32_t
#undef uint32_t
#undef int_least32_t
#undef uint_least32_t
#undef int_fast8_t
#undef uint_fast8_t
#undef int_fast16_t
#undef uint_fast16_t

typedef long int32_t;
typedef unsigned long uint32_t;
typedef long int_least32_t;
typedef unsigned long uint_least32_t;
typedef int int_fast8_t;
typedef unsigned int uint_fast8_t;
typedef int int_fast16_t;
typedef unsigned int uint_fast16_t;

#undef INT_FAST8_MIN
#undef INT_FAST8_MAX
#undef UINT_FAST8_MAX
#undef INT_FAST16_MIN
#undef INT_FAST16_MAX
#undef UINT_FAST16_MAX
#define INT_FAST8_MIN INT32_MIN
#define INT_FAST8_MAX INT32_MAX
#define UINT_FAST8_MAX UINT32_MAX
#define INT_FAST16_MIN INT32_MIN
#define INT_FAST16_MAX INT32_MAX
#define UINT_FAST16_MAX UINT32_MAX

#endif
