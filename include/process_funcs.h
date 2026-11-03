#pragma once

#include "parameters.h"

double calc_digital_period(uint32_t reg)
{
    uint32_t rising_edge = 0u;
    uint32_t leading_index = 0u;
    static uint64_t time0 = 0u, time1 = 0u;
    float period = 0;

    rising_edge = reg & ~(reg >> 1);

    if (rising_edge) {
        leading_index = 8 * sizeof(rising_edge) - 1 - __builtin_clz(rising_edge);
        time1 = time0;
        time0 = timer_hw->timerawl - leading_index * INPUT_TIME_US;
        rising_edge ^= 1 << leading_index;
        if (rising_edge) {
            leading_index = 8 * sizeof(rising_edge) - 1 - __builtin_clz(rising_edge);
            time1 = time0;
            time0 = timer_hw->timerawl - leading_index * INPUT_TIME_US;
        }

        period = (time0 - time1) / 1000000.f;
    }

    return period;
}

//buf: buffer to read from 
//buf_time: SAMPLE_TIME_US
double calc_digital_period2(uint32_t* buf, double buf_time) {
    uint32_t rising_edge[BUF_LEN] = {0}; 

    // finds rising edges in buffer
    for (int i = 0; i < BUF_LEN - 1; i++) {   
        rising_edge[i] = ~buf[i] & ((buf[i] >> 1) | //if bit 0 and next bit 1, rising edge 
            (buf[i + 1] << (sizeof(buf[i]) * 8 - 1))); // OR if next bit 1 
    }

    int num_cycles = -1;
    int starting_index = -1, ending_index = -1;

    for (int i = 0; i < BUF_LEN - 1; i++) {
        num_cycles += __builtin_popcount(rising_edge[i]); //counts the number of 1 bits / rising edges 
    }

    if (num_cycles <= 0) return 0; //if only one rising edge or none, return 0
    
    for (int i = 0; i < BUF_LEN - 1; i++) {
        if (!rising_edge[i]) continue;
        starting_index = i * sizeof(rising_edge[0]) + __builtin_ctz(rising_edge[i]); //finds index of first 1 bit
        rising_edge[i] ^= 1 << __builtin_ctz(rising_edge[i]);
        if (starting_index != -1) break; //breaks after finding first rising edge
    }

    for (int i = BUF_LEN - 2; i >= 0; i--) {
        if (!rising_edge[i]) continue;
        ending_index = (i + 1) * sizeof(rising_edge[0]) - 1 - __builtin_clz(rising_edge[i]); //finds index of last 1 bit
        if (ending_index != -1) break; //breaks after finding last rising edge
    }

    return buf_time * ((ending_index - starting_index) / (double)num_cycles) / (sizeof(rising_edge[0]) * BUF_LEN);
}

/*double calc_digital_freq(uint32_t reg) {
    return 1. / calc_period(reg);
}*/

double calc_digital_freq_from_period(double period) {
    return 1. / period;
}

//////////////////////////////////////////////////////////////////////////////

int get_analog_max_index(uint16_t* data, int len) {
    int max_index = 0;
    for (int i = 1; i < len; i++) {
        if (data[i] > data[max_index])
            max_index = i; 
    }
    return max_index;
}

int get_analog_min_index(uint16_t* data, int len) {
    int min_index = 0;
    for (int i = 1; i < len; i++) {
        if (data[i] < data[min_index])
            min_index = i; 
    }
    return min_index;
}

int get_analog_p2p(uint16_t* data, int len) {
    return data[get_analog_max_index(data, len)] - data[get_analog_min_index(data, len)];
}

//////////////////////////////////////////////////////////////////////////////

double calc_digital_period3 (uint32_t* buf, double buf_len, double buf_time) {
    return 0.0;
}