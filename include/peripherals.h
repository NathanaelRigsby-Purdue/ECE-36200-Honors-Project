#pragma once

//////////////////////////////////////////////////////////////////////////////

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

void rotary_encoder_irq(uint gpio, uint32_t events);
void init_rotary_encoders_irq();
void init_rotary_encoders();

//////////////////////////////////////////////////////////////////////////////

#define PIN_TFTLCD_SDI    27
#define PIN_TFTLCD_CS     28
#define PIN_TFTLCD_SCK    30
#define PIN_TFTLCD_DC     31
#define PIN_TFTLCD_nRESET 32

void init_spi_lcd();
void lcdtft_init();
void simulate_three_body_problem();

int display_wave(uint wave_num, int32_t* samples, uint len, float vertical_scale);
void test_display_wave();

//////////////////////////////////////////////////////////////////////////////

#define PIN_DAC1 33
#define PIN_DAC2 34

#define DAC1_RATE 20000
#define DAC2_RATE 20000

void init_dacs();

//////////////////////////////////////////////////////////////////////////////

#define PIN_7SEG_TX 19
#define PIN_7SEG_SCK 18
#define PIN_7SEG_CSn 29

void display_init_spi();
void display_init_dma();
void display_set_msg(char message[8]);