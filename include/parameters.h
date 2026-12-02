#pragma once

#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>

// PIN DEF
#define NUM_SAMPLE_PINS 4
extern const uint32_t sample_pins[]; //defined in core0.c
#define PWM_TEST_PIN 34 //pin that outpits pwm test wave 

// CONSTANTS freq
#define BUF_SAMPLES 32768 // 2^15 bits
#define BUF_BYTES (BUF_SAMPLES / 8) //2^12 bytes
#define DMA_WORD_COUNT (BUF_SAMPLES / 32)
#define BUF_LEN (BUF_SAMPLES / 32) // number of words is 2^10
#define PRINT_TIME_US 1000000 //prints every 1s
#define SAMPLE_RATE 10000000 //sample rate is 1 MHz
#define DOORBELL_NUM_CORE0_TO_CORE1 0
#define DOORBELL_NUM_CORE1_TO_CORE0 1

#define FREQ_HZ 5000
#define INPUT_TIME_US (1000000 / (2 * FREQ_HZ))

//volatile uint32_t buf_time[2]; //not sure if i need this
extern volatile bool pending_core0; // core 1 finished a buffer
extern volatile bool pending_core1; // core 0 is done reading
extern volatile bool core1_cur_buf_full;