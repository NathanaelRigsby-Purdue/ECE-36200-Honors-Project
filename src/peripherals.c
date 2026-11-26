#include "pico/stdlib.h"
#include "peripherals.h"
#include "hardware/spi.h"
#include "hardware/pwm.h"
#include "hardware/dma.h"
#include "lcd.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

//////////////////////////////////////////////////////////////////////////////

/* Rotary Encoders */

//0 is farther from the proton, 1 is closer to the proton
RotaryEncoder rotary_encoder[2] = {
    {.rotation = 0, .held = false},
    {.rotation = 0, .held = false}
};

void rotary_encoder_irq(uint gpio, uint32_t events) {
    gpio_acknowledge_irq(gpio, events);

    switch (gpio) {
        case PIN_RE1_A:
            rotary_encoder[0].rotation += (gpio_get(PIN_RE1_B) ? 1 : -1) * (events & GPIO_IRQ_EDGE_FALL ? 1 : -1);
            break;
        case PIN_RE1_E:
            rotary_encoder[0].held = events & GPIO_IRQ_EDGE_RISE;
            break;
        case PIN_RE2_A:
            rotary_encoder[1].rotation += (gpio_get(PIN_RE2_B) ? 1 : -1) * (events & GPIO_IRQ_EDGE_FALL ? 1 : -1);
            break;
        case PIN_RE2_E:
            rotary_encoder[1].held = events & GPIO_IRQ_EDGE_RISE;
            break;
        default:
            break;
    }
}

void init_rotary_encoders_irq() {
    //had to increase PICO_MAX_SHARED_IRQ_HANDLERS from 4 to 5
    gpio_set_irq_enabled_with_callback(PIN_RE1_A, GPIO_IRQ_EDGE_FALL | GPIO_IRQ_EDGE_RISE, true, rotary_encoder_irq);
    gpio_set_irq_enabled_with_callback(PIN_RE1_E, GPIO_IRQ_EDGE_FALL | GPIO_IRQ_EDGE_RISE, true, rotary_encoder_irq);
    gpio_set_irq_enabled_with_callback(PIN_RE2_A, GPIO_IRQ_EDGE_FALL | GPIO_IRQ_EDGE_RISE, true, rotary_encoder_irq);
    gpio_set_irq_enabled_with_callback(PIN_RE2_E, GPIO_IRQ_EDGE_FALL | GPIO_IRQ_EDGE_RISE, true, rotary_encoder_irq);
}

void init_rotary_encoders() {
    gpio_init(PIN_RE1_A);
    gpio_init(PIN_RE1_B);
    gpio_init(PIN_RE1_E);
    gpio_init(PIN_RE2_A);
    gpio_init(PIN_RE2_B);
    gpio_init(PIN_RE2_E);

    gpio_set_dir(PIN_RE1_A, GPIO_IN);
    gpio_set_dir(PIN_RE1_B, GPIO_IN);
    gpio_set_dir(PIN_RE1_E, GPIO_IN);
    gpio_set_dir(PIN_RE2_A, GPIO_IN);
    gpio_set_dir(PIN_RE2_B, GPIO_IN);
    gpio_set_dir(PIN_RE2_E, GPIO_IN);
}

//////////////////////////////////////////////////////////////////////////////

/* TFT LCD Display */

void init_spi_lcd() {
    gpio_set_function(PIN_TFTLCD_CS, GPIO_FUNC_SIO);
    gpio_set_function(PIN_TFTLCD_DC, GPIO_FUNC_SIO);
    gpio_set_function(PIN_TFTLCD_nRESET, GPIO_FUNC_SIO);

    gpio_set_dir(PIN_TFTLCD_CS, GPIO_OUT);
    gpio_set_dir(PIN_TFTLCD_DC, GPIO_OUT);
    gpio_set_dir(PIN_TFTLCD_nRESET, GPIO_OUT);

    gpio_put(PIN_TFTLCD_CS, 1); // CS high
    gpio_put(PIN_TFTLCD_DC, 0); // DC low
    gpio_put(PIN_TFTLCD_nRESET, 1); // nRESET high

    // initialize SPI1 with 48 MHz clock
    gpio_set_function(PIN_TFTLCD_SCK, GPIO_FUNC_SPI);
    gpio_set_function(PIN_TFTLCD_SDI, GPIO_FUNC_SPI);
    spi_init(spi1, 100 * 1000 * 1000);
    spi_set_format(spi1, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
}

void lcdtft_init() {
    //init_spi_lcd();
    LCD_Setup();
    LCD_Clear(0x0000); // Clear the screen to black

    #define N_BODIES   3      // Number of bodies in the simulation
    #define G          12.0f  // Gravitational constant
    #define DT         0.01f // Simulation time step
    #define SOFTENING  5.0f   // Prevents extreme forces at close range

    // Colors as per the 16-bit RGB565 specification.
    #define BLACK      0x0000
    #define RED        0xF800
    #define LIME       0x07E0   // brighter green
    #define BLUE       0x001F

    // Clear everything so we start from scratch
    LCD_Clear(BLACK);
}

void simulate_three_body_problem() {
    // Make things easier to keep track of for each "body".
    typedef struct {
        float x, y, vx, vy, mass;
        uint16_t color;
    } Body;

    // Initialize all bodies in a compact list
    static Body bodies[N_BODIES] = {
        { .x=120.0f, .y=100.0f, .vx= 1.2f, .vy= 0.5f, .mass=20.0f, .color=RED  },
        { .x=180.0f, .y=250.0f, .vx=-0.8f, .vy=-1.0f, .mass=25.0f, .color=LIME },
        { .x= 60.0f, .y=250.0f, .vx= 0.5f, .vy= 0.9f, .mass=30.0f, .color=BLUE }
    };

    // Calculate accelerations and update velocities
    for (int i = 0; i < N_BODIES; i++) {
        float total_accel_x = 0.0f;
        float total_accel_y = 0.0f;

        for (int j = 0; j < N_BODIES; j++) {
            if (i == j) continue;

            float dx = bodies[j].x - bodies[i].x;
            float dy = bodies[j].y - bodies[i].y;
            // d^2 = dx^2 + dy^2 (+ a fake softening factor to avoid collisions)
            float dist_sq = dx * dx + dy * dy + SOFTENING;
            // Newton's law of gravitation: F = G * m1 * m2 / d^2
            float inv_dist_cubed = 1.0f / (dist_sq * sqrtf(dist_sq));
            
            // Acceleration = Force / mass, but we multiply by mass to get the force directly
            // so we can use it to update velocity directly.
            total_accel_x += dx * inv_dist_cubed * bodies[j].mass * G;
            total_accel_y += dy * inv_dist_cubed * bodies[j].mass * G;
        }
        bodies[i].vx += total_accel_x * DT;
        bodies[i].vy += total_accel_y * DT;
    }
    
    // Update positions and draw each body
    for (int i = 0; i < N_BODIES; i++) {
        // new position = old position + velocity * time step
        bodies[i].x += bodies[i].vx * DT;
        bodies[i].y += bodies[i].vy * DT;

        // Wrap around screen edges
        if (bodies[i].x < 0)    bodies[i].x += 240;
        if (bodies[i].x >= 240) bodies[i].x -= 240;
        if (bodies[i].y < 0)    bodies[i].y += 320;
        if (bodies[i].y >= 320) bodies[i].y -= 320;

        LCD_DrawPoint((uint16_t)bodies[i].x, (uint16_t)bodies[i].y, bodies[i].color);
    }

    // Slow it WAY down so we can see the planets interact with each other!
    sleep_ms(1);
}

int display_wave(uint wave_num, int32_t* samples, uint len, float vertical_scale) {
    if (wave_num < 0 || wave_num > 3) return 1;
    if (len < 0) return 1;
    if (len > LCD_W) len = LCD_W;

    uint vertical_offset = LCD_H * (wave_num + 0.5) / 4.0;

    for (int i = 0; i < len - 1; i++) {
        LCD_DrawLine(i, vertical_offset + vertical_scale * samples[i], i+1, vertical_offset + vertical_scale * samples[i+1], GREEN);
    }
    
    return 0;
}

#define NUM_DATA_POINTS 150
void test_display_wave() {
    int32_t samples [NUM_DATA_POINTS];
    for (int i = 0; i < NUM_DATA_POINTS; i++) {
        samples[i] = 20 * sin(i / 15.0);
    }
    display_wave(0, samples, NUM_DATA_POINTS, 1);
}

void display_wave_digital(uint32_t* samples, uint len) {
    LCD_Clear(WHITE);

    uint display_len = (32 * len < LCD_W) ? 32 * len : LCD_W;
    for (int i = 0; i < display_len - 1; i++) {
        LCD_DrawLine(i, LCD_H / 2 + (samples[i / 32] >> (i % 32) & 1u) * LCD_H / 4, i+1, LCD_H / 2 + (samples[(i+1) / 32] >> ((i+1) % 32) & 1u) * LCD_H / 4, RED);
    }
}

//////////////////////////////////////////////////////////////////////////////

#define N 1000 // Size of the wavetable
short int wavetable[N];

int step0 = 0;
int offset0 = 0;
int step1 = 0;
int offset1 = 0;
int volume = 2400;

void init_wavetable(void) {
    for(int i=0; i < N; i++)
        wavetable[i] = (16383 * sin(2 * M_PI * i / N)) + 16384;
}

void dac1_pwm_handler() {
    // get GPIO pin 36's PWM slice number
    uint slice_num = pwm_gpio_to_slice_num(PIN_DAC1);

    // acknowledge the interrupt request
    pwm_clear_irq(slice_num);

    // increment offset0 & offset1 by step0 & step1, respectively
    offset0 += step0;
    offset1 += step1;

    // correct offset0 & offset1 if out of bounds
    if (offset0 >= N << 16)
        offset0 -= N << 16;
    if (offset1 >= N << 16)
        offset1 -= N << 16;
    
    // calculate the needed duty cycle as determined by the current sample in the wavetable
    int samp = (wavetable[offset0 >> 16] + wavetable[offset1 >> 16]) / 2;
    samp *= (float)pwm_hw->slice[slice_num].top / (1 << 16);

    // set the PWM duty cycle to samp
    pwm_set_gpio_level(PIN_DAC1, samp);
}

void init_dac(uint pin, uint irq_num, uint rate, void (*handler)(void)) {
    gpio_set_function(pin, GPIO_FUNC_PWM);

    uint slice_num = pwm_gpio_to_slice_num(pin);

    pwm_set_clkdiv(slice_num, 150);

    pwm_set_wrap(slice_num, 1000000 / rate - 1);

    pwm_set_gpio_level(pin, 0);

    pwm_set_irq0_enabled(slice_num, true);

    irq_set_exclusive_handler(irq_num, handler);

    irq_set_enabled(irq_num, true);

    pwm_set_enabled(slice_num, true);
}

void init_dacs() {
    init_dac(PIN_DAC1, PWM_IRQ_WRAP_0, DAC1_RATE, dac1_pwm_handler);
    //init_dac(PIN_DAC2, PWM_IRQ_WRAP_1, DAC2_RATE, dac2_pwm_handler);
}

//////////////////////////////////////////////////////////////////////////////

uint16_t __attribute__((aligned(16))) msg[8] = {
    (0 << 8) | 0x3F, // seven-segment value of 0
    (1 << 8) | 0x06, // seven-segment value of 1
    (2 << 8) | 0x5B, // seven-segment value of 2
    (3 << 8) | 0x4F, // seven-segment value of 3
    (4 << 8) | 0x66, // seven-segment value of 4
    (5 << 8) | 0x6D, // seven-segment value of 5
    (6 << 8) | 0x7D, // seven-segment value of 6
    (7 << 8) | 0x07, // seven-segment value of 7
};

void display_init_spi() {
    // initialize spi0
    spi_init(spi0, 0);

    // set the functions of the 7-segment GPIO pins to SPI
    //gpio_set_function(PIN_7SEG_SCK, GPIO_FUNC_SPI);
    gpio_set_function(PIN_7SEG_CSn, GPIO_OUT);
    //gpio_set_function(PIN_7SEG_TX,  GPIO_FUNC_SPI);

    // set spi0's baudrate to 125kHz
    spi_set_baudrate(spi0, 125000);

    // configure the format of SPI communication
    spi_set_format(spi0, 16, 0, 0, SPI_MSB_FIRST);
}


void init_spi_lcdtft_7seg () {
    gpio_set_function(PIN_TFTLCD_CS, GPIO_FUNC_SIO);
    gpio_set_function(PIN_TFTLCD_DC, GPIO_FUNC_SIO);
    gpio_set_function(PIN_TFTLCD_nRESET, GPIO_FUNC_SIO);
    gpio_set_function(PIN_7SEG_CSn, GPIO_FUNC_SIO);

    gpio_set_dir(PIN_TFTLCD_CS, GPIO_OUT);
    gpio_set_dir(PIN_TFTLCD_DC, GPIO_OUT);
    gpio_set_dir(PIN_TFTLCD_nRESET, GPIO_OUT);
    gpio_set_dir(PIN_7SEG_CSn, GPIO_OUT);

    gpio_put(PIN_TFTLCD_CS, 1); // CS high
    gpio_put(PIN_TFTLCD_DC, 0); // DC low
    gpio_put(PIN_TFTLCD_nRESET, 1); // nRESET high
    gpio_put(PIN_7SEG_CSn, 1);

    gpio_set_function(PIN_TFTLCD_SCK, GPIO_FUNC_SPI);
    gpio_set_function(PIN_TFTLCD_SDI, GPIO_FUNC_SPI);
    spi_init(spi1, 100 * 1000 * 1000);
    spi_set_format(spi1, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);

    gpio_set_function(PIN_7SEG_SCK, GPIO_FUNC_SPI);
    gpio_set_function(PIN_7SEG_TX, GPIO_FUNC_SPI);
    spi_init(spi0, 125000);
    spi_set_format(spi0, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
}

void display_init_dma() {
    uint chan = dma_claim_unused_channel(true);
    // configure DMA channel 0 to read from msg & write to spi0's data register
    dma_hw->ch[chan].read_addr = (io_rw_32)msg;
    dma_hw->ch[chan].write_addr = (io_rw_32)&spi0_hw->dr;
    
    // configure DMA channel 0 to repeatedly transfer data packets
    dma_hw->ch[chan].transfer_count = DMA_CH0_TRANS_COUNT_MODE_VALUE_NORMAL << 28 | 0x8u << 0;

    // configure & enable DMA channel 0 to trigger upon spi0's TX DREQ & wrap transfer 16 halfword-sized data packets
    dma_hw->ch[chan].ctrl_trig = 0x0;
    uint32_t temp = DREQ_SPI0_TX << 17 | 0 << 13 | 4 << 8 | 1 << 4 | DMA_CH0_CTRL_TRIG_DATA_SIZE_VALUE_SIZE_HALFWORD << 2 | DMA_CH0_CTRL_TRIG_EN_BITS << 0;
    dma_hw->ch[chan].ctrl_trig = temp;
}

extern char font[]; // Font mapping for 7-segment display

void display_set_msg(char message[8]) {
    int dp_found = 0; 
    int out_idx = 0;
    for (int i = 0; i < 9 && message[i] != '\0'; i++) {
        if (message[i] == '.') {
            if (dp_found) {
                continue; // Ignore additional decimal points
            }
            if (out_idx > 0) {
                msg[out_idx - 1] |= (1 << (7 + 8)); // Set decimal point bit
            }
            dp_found = 1;
        } else {
            uint16_t seg = font[(unsigned char)message[i]] << 8;
            // Insert position bits at bits 8-10
            seg |= (out_idx & 0x7);
            msg[out_idx] = seg;
            out_idx++;
        }
    }
    // Clear remaining digits if message shorter than 8
    for (; out_idx < 8; out_idx++) {
        msg[out_idx] = (out_idx); // Only position bits, blank char
    }


    static int idx = 0;
    gpio_put(PIN_7SEG_CSn, 0);
    spi_write_blocking(spi0, msg + idx, 2);
    gpio_put(PIN_7SEG_CSn, 1);
    idx = (idx + 1) % 8;
}