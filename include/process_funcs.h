#pragma once

#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include "parameters.h"
#include "hardware/uart.h"
#include "shared_buf.h"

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

double calc_digital_period(uint32_t* buf, int len);
double calc_digital_duty_cycle(uint32_t* buf, int len);
double calc_digital_freq_from_period(double period);
uint8_t extract_ch_byte(uint32_t word, int ch);
void update_buf_stats(sample_buf* buf, buf_stats* output, uint32_t mini_bufs[NUM_SAMPLE_PINS][BUF_LEN / NUM_SAMPLE_PINS]);

int get_analog_max_index(int16_t* data, int len);
int get_analog_min_index(int16_t* data, int len);
int get_analog_p2p(int16_t* data, int len);