#include "pico/stdlib.h"
#include "peripherals.h"
#include "hardware/spi.h"
#include "lcd.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

//////////////////////////////////////////////////////////////////////////////

/* Rotary Encoders */

#define PIN_RE1_A 6
#define PIN_RE1_B 5
#define PIN_RE1_E 7
#define PIN_RE2_A 3 
#define PIN_RE2_B 4 
#define PIN_RE2_E 2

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

#define PIN_TFTLCD_SDI    27
#define PIN_TFTLCD_CS     28
#define PIN_TFTLCD_SCK    30
#define PIN_TFTLCD_DC     31
#define PIN_TFTLCD_nRESET 32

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
    init_spi_lcd();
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