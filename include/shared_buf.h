#pragma once

#include "parameters.h"

typedef struct buffer{
    uint32_t arr[BUF_LEN] __attribute__((aligned(4096))); //array of sample data
    int idx_next; //index of the next uint32_t word to write to out of the whole (oldest data)
} sample_buf;

volatile sample_buf buf[2];

typedef struct channel_stats{
    double period; //in microseconds
    double freq; //in Hz
    double duty_cycle; //in %
} ch_stats;