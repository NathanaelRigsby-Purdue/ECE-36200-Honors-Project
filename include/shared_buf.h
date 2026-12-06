#pragma once

#include "parameters.h"

typedef struct buffer{
    uint32_t arr[BUF_LEN] __attribute__((aligned(4096))); //array of sample data
    int idx_next; //index of the next uint32_t word to write to out of the whole (oldest data)
} sample_buf;

typedef enum {
    SAMPLE_RATE_FAST = 40000000, //fast sample rate is 10MHz
    SAMPLE_RATE_SLOW = 400000 //slow sample rate is 100 kHz
} SampleRates;

volatile sample_buf buf[2];
SampleRates cur_sample_rate = SAMPLE_RATE_FAST; //cur_sample_rate starts at 10MHz