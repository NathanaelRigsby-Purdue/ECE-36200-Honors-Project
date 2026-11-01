#pragma once

//////////////////////////////////////////////////////////////////////////////

typedef struct {
    int rotation;
    bool held;
} RotaryEncoder;

extern RotaryEncoder rotary_encoder[2];

void rotary_encoder_irq(uint gpio, uint32_t events);
void init_rotary_encoders_irq();
void init_rotary_encoders();

//////////////////////////////////////////////////////////////////////////////

void init_spi_lcd();
void lcdtft_init();
void simulate_three_body_problem();