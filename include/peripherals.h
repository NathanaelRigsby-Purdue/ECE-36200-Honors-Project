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

//////////////////////////////////////////////////////////////////////////////

#define PIN_DAC1 33
#define PIN_DAC2 34

#define DAC1_RATE 20000
#define DAC2_RATE 20000

void init_dacs();