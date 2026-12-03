#pragma once

#include "parameters.h"

typedef struct uart_format{
    int baud;
    uint data_size; //limit 8 bits
    uart_parity_t parity;
    float stop;
} uart_config;

typedef struct channel_stats{
    double period; //in microseconds
    double freq; //in Hz
    double duty_cycle; //in %
} ch_stats;

typedef struct all_stats{
    ch_stats ch[NUM_SAMPLE_PINS];
} buf_stats;

void update_buf_stats(sample_buf* buf, buf_stats* output){
    double duty_cycle[NUM_SAMPLE_PINS] = {0};
    double frequency[NUM_SAMPLE_PINS] = {0};
    double period[NUM_SAMPLE_PINS] = {0};

    //calc stuff here
    for(int i = 0; i < NUM_SAMPLE_PINS; i++){
        
    }

    for(int i = 0; i < NUM_SAMPLE_PINS; i++){
        frequency[i] = 1. / period[i];
        output -> ch[i].duty_cycle = duty_cycle[i];
        output -> ch[i].freq = frequency[i];
        output -> ch[i].period = period[i];
    }
}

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

uint8_t flip_bits(uint8_t sample){
    uint8_t new = 0;
    for(int i = 0; i < 8; i++){
        new |= ((sample & (1u << (7 - i))) >> (7 - i)) << i;
    }

    return new;
}

//return data bits of a uart signal given the start bit location in a buffer
uint8_t uart_logic_analyzer(uart_config uart_type, sample_buf buf, uint channel, int start_word, int starting_bit, bool* success){
    uint8_t word = 0;
    bool valid = false;
    double samples_per_bit = 4 * SAMPLE_RATE / uart_type.baud;
    int word_idx = start_word;
    int bit_idx = starting_bit;
    int bit_counter = word_idx * 32 + bit_idx;

    bit_counter += .5 * samples_per_bit;
    word_idx = bit_counter / 32;
    bit_idx = bit_counter % 32;

    if (buf.arr[word_idx] & (1u << (31 - bit_idx))){
        *success = false;
        return 0; //if where i expect a start bit is actually high then return NULL
    } 

    //fill in the word with the data bits
    for(int i = 0; i < uart_type.data_size; i++){
        bit_counter += samples_per_bit;
        word_idx = bit_counter / 32;
        bit_idx = bit_counter % 32;

        word |= ((buf.arr[word_idx] & (1u << (31 - bit_idx))) >> (31 - bit_idx)) << (7 - i);
    }

    //check parity
    uint8_t parity = word ^ (word >> 4); //xor two halves of the word
    parity ^= (parity >> 2); //xor two halves of the word
    parity ^= (parity >> 1); //xor two halves of the word
    parity &= 1u; //parity is 1 if odd 0 if even

    bit_counter += samples_per_bit;
    word_idx = bit_counter / 32;
    bit_idx = bit_counter % 32;

    switch (uart_type.parity){
        case UART_PARITY_EVEN:
            if (parity ^ (buf.arr[word_idx] & (1u << (31 - bit_idx)) >> (31 - bit_idx))){
                *success = false;
                return 0;
            }
            valid = true;
            break;
        case UART_PARITY_ODD:
            if (!(parity ^ (buf.arr[word_idx] & (1u << (31 - bit_idx)) >> (31 - bit_idx)))){
                *success = false;
                return 0;
            }
            valid = true;
            break;
    }

    return flip_bits(word);
}
