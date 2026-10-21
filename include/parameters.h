#pragma once

#include <stdlib.h>

// PIN DEF
#define NUM_SAMPLE_PINS 1
const uint sample_pins[] = {33};
#define FREQ_PIN 32

// CONSTANTS freq
//#define SAMPLE_TIME_US 10 //DO NOT WANT TO USE, LIMITS FREQ WE CAN MEASURE  
#define BUF_SAMPLES 80000 //10kB*  8 bits
#define BUF_LEN (BUF_SAMPLES / 32) //80000 bits / 32 uint32 
#define PRINT_TIME_US 500000 //prints every 0.5s
#define INPUT_TIME_US 100 //100k Hz 