#pragma once

#include "parameters.h"

//buf: buffer to read from 
//buf_time: SAMPLE_TIME_US
double calc_digital_period(uint32_t* buf, double buf_time) {
    static uint32_t rising_edge[BUF_LEN] = {0};

    // finds rising edges in buffer
    for (int i = 0; i < BUF_LEN - 1; i++) {
        rising_edge[i] = ~buf[i] & ((buf[i] >> 1) | //if bit 0 and next bit 1, rising edge 
            (buf[i + 1] << (sizeof(buf[i]) * 8 - 1)));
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

double calc_positive_period(uint32_t* buf, double buf_time) {
    uint32_t rising_edge[BUF_LEN] = {0};
    uint32_t falling_edge[BUF_LEN] = {0};

    // finds rising & falling edges in buffer
    for (int i = 0; i < BUF_LEN - 1; i++) {   
        rising_edge[i] = ~buf[i] & ((buf[i] >> 1) | //if bit 0 and next bit 1, rising edge 
            (buf[i + 1] << (sizeof(buf[i]) * 8 - 1)));
        falling_edge[i] = buf[i] & ~((buf[i] >> 1) | //if bit 1 and next bit 0, falling edge 
            (buf[i + 1] << (sizeof(buf[i]) * 8 - 1)));
    }

    int rising_index = -1, falling_index = -1;

    for (int i = 0; i < BUF_LEN - 1; i++) {
        if (!rising_edge[i]) continue;
        rising_index = i * sizeof(rising_edge[0]) + __builtin_ctz(rising_edge[i]); //finds index of first 1 bit
        if (rising_index != -1) break; //breaks after finding first rising edge
    }

    for (int i = rising_index; i < BUF_LEN - 1; i++) {
        if (!falling_edge[i]) continue;
        falling_index = i * sizeof(falling_edge[0]) + __builtin_ctz(falling_edge[i]); //finds index of first 1 bit
        if (falling_index != -1) break; //breaks after finding first falling edge
    }

    if (rising_index == -1 || falling_index == -1) return 0; //if no rising or falling edge, return 0
    return buf_time * (falling_index - rising_index) / (sizeof(rising_edge[0]) * BUF_LEN);
}

double calc_digital_duty_cycle(uint32_t* buf, double buf_time) {
    double period = calc_digital_period(buf, buf_time);
    if (period == 0) return 0; //if no period, return 0

    return calc_positive_period(buf, buf_time) / period;
}

double calc_digital_freq_from_period(double period) {
    return 1. / period;
}

//////////////////////////////////////////////////////////////////////////////

int get_analog_max_index(int16_t* data, int len) {
    int max_index = 0;
    for (int i = 1; i < len; i++) {
        if (data[i] > data[max_index])
            max_index = i; 
    }
    return max_index;
}

int get_analog_min_index(int16_t* data, int len) {
    int min_index = 0;
    for (int i = 1; i < len; i++) {
        if (data[i] < data[min_index])
            min_index = i; 
    }
    return min_index;
}

int get_analog_p2p(int16_t* data, int len) {
    return data[get_analog_max_index(data, len)] - data[get_analog_min_index(data, len)];
}

//////////////////////////////////////////////////////////////////////////////

double calc_digital_period3 (uint32_t* buf, double buf_len, double buf_time) {
    return 0.0;
}