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

//buf: buffer to read from
double calc_digital_period(uint32_t* buf, int len) {
    uint32_t rising_edge[len];

    // finds rising edges in buffer
    for (int i = 0; i < len - 1; i++) {
        rising_edge[i] = ~buf[i] & ((buf[i] << 1) | (buf[i + 1] >> 31)); //if bit 0 and next bit 1, rising edge
    }

    int num_cycles = -1, starting_index = -1, ending_index = -1;

    for (int i = 0; i < len - 1; i++) {
        num_cycles += __builtin_popcount(rising_edge[i]); //counts the number of 1 bits / rising edges 
    }

    if (num_cycles <= 0) return 0; //if only one rising edge or none, return 0
    
    for (int i = 0; i < len - 1; i++) {
        if (!rising_edge[i]) continue;
        starting_index = i * 32 + __builtin_clz(rising_edge[i]); //finds index of first 1 bit
        if (starting_index != -1) break; //breaks after finding first rising edge
    }

    for (int i = len - 2; i >= 0; i--) {
        if (!rising_edge[i]) continue;
        ending_index = (i + 1) * 32 - 1 - __builtin_clz(rising_edge[i]); //finds index of last 1 bit /*should this be ctz??*/
        if (ending_index != -1) break; //breaks after finding last rising edge
    }

    return (((ending_index - starting_index) / (double) num_cycles) * 1e6) / (double) SAMPLE_RATE; //i changed this from SAMPLE_RATE_PER_CHANNEL and idk why this works but it does
}

double calc_positive_period(uint32_t* buf, int len) {
    uint32_t rising_edge[len];
    uint32_t falling_edge[len];

    // finds rising & falling edges in buffer
    for (int i = 0; i < len - 1; i++) {   
        rising_edge[i] = ~buf[i] & ((buf[i] << 1) | (buf[i + 1] >> 31)); //if bit 0 and next bit 1, rising edge 
        falling_edge[i] = buf[i] & ~((buf[i] << 1) | (buf[i + 1] >> 31)); //if bit 1 and next bit 0, falling edge 
    }

    int rising_index = -1, falling_index = -1;

    for (int i = 0; i < len - 1; i++) {
        if (!rising_edge[i]) continue;
        rising_index = i * 32 + __builtin_clz(rising_edge[i]); //finds index of first 1 bit
        if (rising_index != -1) break; //breaks after finding first rising edge
    }

    if (rising_index == -1) return 0; //no negative numbers from not finding any rising edges

    for (int i = rising_index / 32; i < len - 1; i++) {
        uint32_t edges = falling_edge[i];
        if (i == rising_index / 32) {
            edges &= (0xFFFFFFFFu >> (rising_index % 32));
        }
        if (!edges) continue;
        falling_index = i * 32 + __builtin_clz(edges); //finds index of first 1 bit
        if (falling_index != -1) break; //breaks after finding first falling edge
    }

    if (falling_index == -1) return 0; //if no falling edge, return 
    return ((falling_index - rising_index) * 1e6) / (double) SAMPLE_RATE_PER_CHANNEL;
    //return (double) len / SAMPLE_RATE_PER_CHANNEL * (falling_index - rising_index) / (sizeof(rising_edge[0]) * 8 * len);
}

double calc_digital_duty_cycle_from_period(uint32_t* buf, double period, int len) {
    if (period <= 0.0) return 0.0;
    return 100.0 * calc_positive_period(buf, len) / period; //if no period return 0, otherwise convert to %
}

double calc_digital_freq_from_period(double period) {
    if (period <= 0.0) return 0.0;
    return 1e6 / period; //if no period return 0, otherwise convert to Hz
}

uint8_t extract_ch_byte(uint32_t word, int ch){
    //extract ch byte
    uint32_t ch_byte = (word >> (ch)) & 0x11111111u; //grab the 8 bits from the channel in each word
    ch_byte = (ch_byte | (ch_byte >> 3)) & 0x03030303u; //squish the bits down to 25:24, 17:16, 9:8, and 1:0
    ch_byte = (ch_byte | (ch_byte >> 6)) & 0x000F000Fu; //squish the bits again to 19:16 and 3:0
    ch_byte = (ch_byte | (ch_byte >> 12)) & 0x00000000FFu; //squish down to 7:0
    return (uint8_t) ch_byte;
}

void update_buf_stats(sample_buf* buf, buf_stats* output){
    //initialize stats arrays
    double duty_cycle[NUM_SAMPLE_PINS] = {0};
    double frequency[NUM_SAMPLE_PINS] = {0};
    double period[NUM_SAMPLE_PINS] = {0};
    uint32_t mini_bufs[NUM_SAMPLE_PINS][BUF_LEN / NUM_SAMPLE_PINS];


    //prepare 4 mini buffers to send to calc_digital_period
    int word_idx = buf -> idx_next % BUF_LEN;
    for(int i = 0; i < BUF_LEN / NUM_SAMPLE_PINS; i++){
        uint32_t word0 = buf -> arr[word_idx]; 
        if (++word_idx == BUF_LEN) word_idx = 0;
        uint32_t word1 = buf -> arr[word_idx];
        if (++word_idx == BUF_LEN) word_idx = 0;
        uint32_t word2 = buf -> arr[word_idx];
        if (++word_idx == BUF_LEN) word_idx = 0;
        uint32_t word3 = buf -> arr[word_idx];
        if (++word_idx == BUF_LEN) word_idx = 0;

        for(int ch = 0; ch < NUM_SAMPLE_PINS; ch++){
            mini_bufs[ch][i] =  (uint32_t) extract_ch_byte(word0, ch) << 24 | 
                                (uint32_t) extract_ch_byte(word1, ch) << 16 | 
                                (uint32_t) extract_ch_byte(word2, ch) << 8 | 
                                extract_ch_byte(word3, ch);
        }
    }

    //calc + update stats of each channel
    for(int ch = 0; ch < NUM_SAMPLE_PINS; ch++){
        period[ch] = calc_digital_period(mini_bufs[ch], BUF_LEN / NUM_SAMPLE_PINS);
        frequency[ch] = calc_digital_freq_from_period(period[ch]);
        duty_cycle[ch] = calc_digital_duty_cycle_from_period(mini_bufs[ch], period[ch], BUF_LEN / NUM_SAMPLE_PINS);

        output -> ch[ch].duty_cycle = duty_cycle[ch];
        output -> ch[ch].freq = frequency[ch];
        output -> ch[ch].period = period[ch];
    }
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

/*uint8_t flip_bits(uint8_t sample){
    uint8_t new = 0;
    for(int i = 0; i < 8; i++){
        new |= ((sample & (1u << (7 - i))) >> (7 - i)) << i;
    }

    return new;
}*/

//return data bits of a uart signal given the start bit location in a buffer
// uint8_t uart_logic_analyzer(uart_config uart_type, sample_buf buf, uint channel, int start_word, int starting_bit, bool* success){
//     uint8_t word = 0;
//     bool valid = false;
//     double samples_per_bit = 4 * SAMPLE_RATE / uart_type.baud;
//     int word_idx = start_word;
//     int bit_idx = starting_bit;
//     int bit_counter = word_idx * 32 + bit_idx;

//     bit_counter += .5 * samples_per_bit;
//     word_idx = bit_counter / 32;
//     bit_idx = bit_counter % 32;

//     if (buf.arr[word_idx] & (1u << (31 - bit_idx))){
//         *success = false;
//         return 0; //if where i expect a start bit is actually high then return NULL
//     } 

//     //fill in the word with the data bits
//     for(int i = 0; i < uart_type.data_size; i++){
//         bit_counter += samples_per_bit;
//         word_idx = bit_counter / 32;
//         bit_idx = bit_counter % 32;

//         word |= ((buf.arr[word_idx] & (1u << (31 - bit_idx))) >> (31 - bit_idx)) << (7 - i);
//     }

//     //check parity
//     uint8_t parity = word ^ (word >> 4); //xor two halves of the word
//     parity ^= (parity >> 2); //xor two halves of the word
//     parity ^= (parity >> 1); //xor two halves of the word
//     parity &= 1u; //parity is 1 if odd 0 if even

//     bit_counter += samples_per_bit;
//     word_idx = bit_counter / 32;
//     bit_idx = bit_counter % 32;

//     switch (uart_type.parity){
//         case UART_PARITY_EVEN:
//             if (parity ^ (buf.arr[word_idx] & (1u << (31 - bit_idx)) >> (31 - bit_idx))){
//                 *success = false;
//                 return 0;
//             }
//             valid = true;
//             break;
//         case UART_PARITY_ODD:
//             if (!(parity ^ (buf.arr[word_idx] & (1u << (31 - bit_idx)) >> (31 - bit_idx)))){
//                 *success = false;
//                 return 0;
//             }
//             valid = true;
//             break;
//     }

//     return flip_bits(word);
// }
