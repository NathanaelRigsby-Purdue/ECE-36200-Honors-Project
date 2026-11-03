#pragma once

#include <stdlib.h>
#include <stdint.h>

// PIN DEF
#define NUM_SAMPLE_PINS 1
extern const uint32_t sample_pins[]; //defined in core0.c
#define FREQ_PIN 36 //pin that outpits pwm test wave 

// CONSTANTS freq
//#define SAMPLE_TIME_US 10 //DO NOT WANT TO USE, LIMITS FREQ WE CAN MEASURE  
#define BUF_SAMPLES 32000 //10kB*  8 bits (80000)
#define BUF_LEN (BUF_SAMPLES / 32) // 80000 bits / 32 = 2500 uint32s
#define PRINT_TIME_US 500000 //prints every 0.5s
#define INPUT_TIME_US 20000 //10 Hz
#define SAMPLE_TIME_US 25 //samples every 100us, want to be user input eventually 
#define DOORBELL_NUM_CORE0_TO_CORE1 0
#define DOORBELL_NUM_CORE1_TO_CORE0 1

//volatile uint32_t buf_time[2]; //not sure if i need this