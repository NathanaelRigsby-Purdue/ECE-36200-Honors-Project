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
//#define SAMPLE_RATE_PER_CHANNEL 10000000 //10MHz per channel
//#define SAMPLE_RATE (SAMPLE_RATE_PER_CHANNEL * 4) //get the right sample rate because there are 4 channels
#define DOORBELL_NUM_CORE0_TO_CORE1 0
#define DOORBELL_NUM_CORE1_TO_CORE0 1

#define STARTUP_IDLE_TIME_MS 3000

extern volatile bool pending_core0; // core 1 finished a buffer
extern volatile bool pending_core1; // core 0 is done reading
extern volatile bool core1_cur_buf_full;

// analog definitions
//////////////////////////////////////////////////////////////////////////////
#define ADC_PIN         44 // GPIO 40-47
#define ADC_CHANNEL     (ADC_PIN - 40)
#define ANALOG_SAMPLES  4096 // power of 2; CMSIS RFFT size
#define SAMPLE_RATE_HZ  500000 // 500 kS/s max
#define ADC_CLK_HZ      48000000

#define SINGLE_FLAG     0x100u // tag in the FIFO word: this buffer was a one-shot
#define ANALOG_DEBUG_PRINT 1 // 1 = print measurements to UART twice a second