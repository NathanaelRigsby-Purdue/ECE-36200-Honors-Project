#pragma once

#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "hardware/pwm.h"
#include "hardware/dma.h"
#include "lcd.h"
#include "user_input.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "hardware/pio.h"
#include "shared_buf.h"
#include "process_funcs.h"
#include "core0.h"

//////////////////////////////////////////////////////////////////////////////

// ROTARY ENCODERS //

#define PIN_RE1_A 6
#define PIN_RE1_B 5
#define PIN_RE1_E 7
#define PIN_RE2_A 3 
#define PIN_RE2_B 4 
#define PIN_RE2_E 2

typedef struct {
    int rotation;
    bool held;
} RotaryEncoder;

extern RotaryEncoder rotary_encoder[2];

void rotenc_isr(uint gpio, uint32_t events);
void rotenc_init_irq();
void rotenc_init();

// ROTARY ENCODERS //

//////////////////////////////////////////////////////////////////////////////

// TFT LCD DISPLAY //

#define PIN_TFTLCD_SDI    27
#define PIN_TFTLCD_CSn    28
#define PIN_TFTLCD_SCK    30
#define PIN_TFTLCD_DC     31
#define PIN_TFTLCD_nRESET 32

void tftlcd_init_spi();
void tftlcd_init();
void simulate_three_body_problem();

//#define TEST_WAVE_NUM_DATA_POINTS 150

//int tftlcd_display_wave(uint wave_num, int32_t* samples, uint len, float vertical_scale);
//void tftlcd_display_test_wave();

u16 get_ch_color(uint ch_num);
//void tftlcd_display_wave(uint ch_num, bool isAnalog, uint32_t* samples, uint len);
void tftlcd_display_wave_info(uint ch_num, uint pin_num, bool isAnalog);
void tftlcd_display_select_box(uint ch_num, bool clear);

// LCD TFT DISPLAY //

//////////////////////////////////////////////////////////////////////////////

// DACs //

#define PIN_DAC1 33
#define PIN_DAC2 34

#define DAC1_RATE 20000
#define DAC2_RATE 20000

void dacs_init_wavetable(void);
void dacs_dac1_pwm_handler();
void dacs_dac_init(uint pin, uint irq_num, uint rate, void (*handler)(void));
void dacs_init();

// DACs //

//////////////////////////////////////////////////////////////////////////////

// 7-SEGMENT DISPLAY //

#define PIN_7SEG_TX  19
#define PIN_7SEG_SCK 18
#define PIN_7SEG_CSn 29

bool ssd_timer_cb(repeating_timer_t *rt);
void ssd_start_refresh();
void ssd_init_pio_dma();

void ssd_init_spi();
void ssd_init_dma();
void ssd_set_msg(char message[8]);

void ssd_disp_freq(float freq);
void ssd_disp_period(float period);
void ssd_disp_duty_cycle(float duty_cycle);
void ssd_clear();
void ssd_disp_calc(bool display, void* channel_stats, bool is_analog);

// 7-SEGMENT DISPLAY //

//////////////////////////////////////////////////////////////////////////////

// KEYPAD //

#define PIN_KEYPAD_ROW4 8 // assumed {ROW4, ROW3, ROW2, ROW1}
#define PIN_KEYPAD_COL4 12 // assumed {COL4, COL3, COL2, COL1}

extern int keypad_col;
extern bool keypad_state[16];
extern const char keypad_keymap[17];

void keypad_init_pins();
void keypad_init_timer();
void keypad_drive_col();
uint8_t keypad_read_rows();
void keypad_isr();

// KEYPAD //

//////////////////////////////////////////////////////////////////////////////

#define PIN_SDCARD_TX  19
#define PIN_SDCARD_RX  20
#define PIN_SDCARD_SCK 18
#define PIN_SDCARD_CSn 17

// SD CARD //

void write_to_sd_card(uint32_t* buf, int length, char* file, uint ch_num);

// SD CARD //

//////////////////////////////////////////////////////////////////////////////

#define PIN_LED_YELLOW 23
#define PIN_LED_GREEN  24
#define PIN_LED_BLUE   25
#define PIN_LED_RED    22

// LEDs //

void leds_init();
void leds_write(uint8_t led_on_mask);

// LEDs //