#pragma once

#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>

// PIN DEF
#define NUM_SAMPLE_PINS 4
extern const uint32_t sample_pins[]; //defined in core0.c
#define PWM_TEST_PIN 34 //pin that outpits pwm test wave 

// CONSTANTS freq
//#define SAMPLE_TIME_US 10 //DO NOT WANT TO USE, LIMITS FREQ WE CAN MEASURE  
#define BUF_SAMPLES 4096 // 10kB x 8 bits (80000)
#define DMA_RING_SIZE 12 //keep this as log2(BUF_SAMPLES)
#define DMA_WORD_COUNT (BUF_SAMPLES / 32)
#define BUF_LEN (BUF_SAMPLES / 32) // 80000 bits / 32 = 2500 uint32s
#define PRINT_TIME_US 500000 //prints every 0.5s
#define SAMPLE_RATE 100000 //sample rate is 10 MHz
#define DOORBELL_NUM_CORE0_TO_CORE1 0
#define DOORBELL_NUM_CORE1_TO_CORE0 1

#define FREQ_HZ 5000
#define INPUT_TIME_US (1000000 / (2 * FREQ_HZ))

//volatile uint32_t buf_time[2]; //not sure if i need this
extern volatile bool pending_core0; // core 1 finished a buffer
extern volatile bool pending_core1; // core 0 is done reading
extern volatile bool core1_cur_buf_full;