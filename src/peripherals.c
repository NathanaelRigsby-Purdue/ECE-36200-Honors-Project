#include "peripherals.h"
#include "sdcard.h"
#include "process_funcs.h"
#include "parameters.h"

//////////////////////////////////////////////////////////////////////////////

// ROTARY ENCODERS //

//0 is farther from the proton, 1 is closer to the proton
RotaryEncoder rotary_encoder[2] = {
    {.rotation = 0, .held = false},
    {.rotation = 0, .held = false}
};

uint32_t time_of_last_update;

void rotenc_isr(uint gpio, uint32_t events) {
    gpio_acknowledge_irq(gpio, events);

    if (time_of_last_update - time_us_32() < 100000) return;
    time_of_last_update = time_us_32();

    switch (gpio) {
        case PIN_RE1_A:
            rotary_encoder[0].rotation += (gpio_get(PIN_RE1_B) ? 1 : -1) * (events & GPIO_IRQ_EDGE_FALL ? 1 : -1);
            ch_scroll += 5 * ch_zoom * (gpio_get(PIN_RE1_B) ? 1 : -1) * (events & GPIO_IRQ_EDGE_FALL ? 1 : -1);
            break;
        case PIN_RE1_E:
            rotary_encoder[0].held = events & GPIO_IRQ_EDGE_RISE;
            break;
        case PIN_RE2_A:
            rotary_encoder[1].rotation += (gpio_get(PIN_RE2_B) ? 1 : -1) * (events & GPIO_IRQ_EDGE_FALL ? 1 : -1);
            ch_zoom *= pow(1.1f, (gpio_get(PIN_RE2_B) ? 1 : -1) * (events & GPIO_IRQ_EDGE_FALL ? -1 : 1));
            break;
        case PIN_RE2_E:
            rotary_encoder[1].held = events & GPIO_IRQ_EDGE_RISE;
            break;
        default:
            break;
    }
    printf("ds");
}

void rotenc_init_irq() {
    //had to increase PICO_MAX_SHARED_IRQ_HANDLERS from 4 to 5
    gpio_set_irq_enabled_with_callback(PIN_RE1_A, GPIO_IRQ_EDGE_FALL | GPIO_IRQ_EDGE_RISE, true, rotenc_isr);
    gpio_set_irq_enabled_with_callback(PIN_RE1_E, GPIO_IRQ_EDGE_FALL | GPIO_IRQ_EDGE_RISE, true, rotenc_isr);
    gpio_set_irq_enabled_with_callback(PIN_RE2_A, GPIO_IRQ_EDGE_FALL | GPIO_IRQ_EDGE_RISE, true, rotenc_isr);
    gpio_set_irq_enabled_with_callback(PIN_RE2_E, GPIO_IRQ_EDGE_FALL | GPIO_IRQ_EDGE_RISE, true, rotenc_isr);
}

void rotenc_init() {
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

// ROTARY ENCODERS //

//////////////////////////////////////////////////////////////////////////////

// TFT LCD DISPLAY //

void tftlcd_init_spi() {
    gpio_set_function(PIN_TFTLCD_CSn, GPIO_FUNC_SIO);
    gpio_set_function(PIN_TFTLCD_DC, GPIO_FUNC_SIO);
    gpio_set_function(PIN_TFTLCD_nRESET, GPIO_FUNC_SIO);

    gpio_set_dir(PIN_TFTLCD_CSn, GPIO_OUT);
    gpio_set_dir(PIN_TFTLCD_DC, GPIO_OUT);
    gpio_set_dir(PIN_TFTLCD_nRESET, GPIO_OUT);

    gpio_put(PIN_TFTLCD_CSn, 1); // CS high
    gpio_put(PIN_TFTLCD_DC, 0); // DC low
    gpio_put(PIN_TFTLCD_nRESET, 1); // nRESET high

    // initialize SPI1 with 48 MHz clock
    gpio_set_function(PIN_TFTLCD_SCK, GPIO_FUNC_SPI);
    gpio_set_function(PIN_TFTLCD_SDI, GPIO_FUNC_SPI);
    spi_init(spi1, 100 * 1000 * 1000);
    spi_set_format(spi1, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
}

void tftlcd_init() {
    //init_spi_lcd();
    LCD_Setup();
    LCD_Clear(0x0000); // Clear the screen to black

    #define N_BODIES   3      // Number of bodies in the simulation
    #define G          12.0f  // Gravitational constant
    #define DT         0.01f // Simulation time step
    #define SOFTENING  5.0f   // Prevents extreme forces at close range

    // Colors as per the 16-bit RGB565 specification.
    //#define BLACK      0x0000
    //#define RED        0xF800
    #define LIME       0x07E0   // brighter green
    //#define BLUE       0x001F

    // Clear everything so we start from scratch
    LCD_Clear(BLACK);
}

void tftlcd_simulate_three_body_problem() {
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

/*int tftlcd_display_wave(uint wave_num, int32_t* samples, uint len, float vertical_scale) {
    if (wave_num < 0 || wave_num > 3) return 1;
    if (len < 0) return 1;
    if (len > LCD_W) len = LCD_W;

    uint vertical_offset = LCD_H * (wave_num + 0.5) / 4.0;

    for (int i = 0; i < len - 1; i++) {
        LCD_DrawLine(i, vertical_offset + vertical_scale * samples[i], i+1, vertical_offset + vertical_scale * samples[i+1], GREEN);
    }
    
    return 0;
}*/

/*void tftlcd_display_test_wave() {
    int32_t samples [TEST_WAVE_NUM_DATA_POINTS];
    for (int i = 0; i < TEST_WAVE_NUM_DATA_POINTS; i++) {
        samples[i] = 20 * sin(i / 15.0);
    }
    display_wave(0, samples, TEST_WAVE_NUM_DATA_POINTS, 1);
}*/

u16 get_ch_color(uint ch_num) {
    switch (ch_num) {
        case 0:
            return YELLOW;
        case 1:
            return GREEN;
        case 2:
            return BLUE;
        case 3:
            return MAGENTA;
        default:
            return RED;
    }
}



// TFT LCD DISPLAY //

//////////////////////////////////////////////////////////////////////////////

// DACs //

#define N 1000 // Size of the wavetable
short int wavetable[N];

int step0 = 0;
int offset0 = 0;
int step1 = 0;
int offset1 = 0;
int volume = 2400;

void dacs_init_wavetable(void) {
    for(int i=0; i < N; i++)
        wavetable[i] = (16383 * sin(2 * M_PI * i / N)) + 16384;
}

void dacs_dac1_pwm_handler() {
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

void dacs_dac_init(uint pin, uint irq_num, uint rate, void (*handler)(void)) {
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

void dacs_init() {
    init_dac(PIN_DAC1, PWM_IRQ_WRAP_0, DAC1_RATE, dacs_dac1_pwm_handler);
    //init_dac(PIN_DAC2, PWM_IRQ_WRAP_1, DAC2_RATE, dacs_dac2_pwm_handler);
}

// DACs //

//////////////////////////////////////////////////////////////////////////////

// 7-SEGMENT DISPLAY //

int ssd_dma_channel = 5;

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

void ssd_init_spi() {
    // set the functions of the 7-segment GPIO pins to SPI
    gpio_set_function(PIN_7SEG_CSn, GPIO_OUT);
    gpio_set_function(PIN_7SEG_SCK, GPIO_FUNC_SPI);
    gpio_set_function(PIN_7SEG_TX, GPIO_FUNC_SPI);

    // initialize spi0 with a baudrate of 125kHz
    spi_init(spi0, 125 * 1000);

    // configure the format of SPI communication
    spi_set_format(spi0, 16, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
}

bool ssd_timer_cb(repeating_timer_t *rt) {
    static int idx = 0;
    gpio_put(PIN_7SEG_CSn, 0);
    spi_write16_blocking(spi0, &msg[idx], 1);
    gpio_put(PIN_7SEG_CSn, 1);
    idx = (idx + 1) % 8;
    return true;
}

// Call this once during setup (1000 us = 1 kHz digit scan rate)
void ssd_start_refresh() {
    irq_set_priority(TIMER1_IRQ_0, 0x00);
    static repeating_timer_t timer;
    add_repeating_timer_us(-1000, ssd_timer_cb, NULL, &timer);
}

void ssd_init_dma() {
    // configure DMA channel 0 to read from msg & write to spi0's data register
    dma_hw->ch[ssd_dma_channel].read_addr = (io_rw_32)msg;
    dma_hw->ch[ssd_dma_channel].write_addr = (io_rw_32)&spi0_hw->dr;
    
    // configure DMA channel 0 to repeatedly transfer data packets
    dma_hw->ch[ssd_dma_channel].transfer_count = DMA_CH0_TRANS_COUNT_MODE_VALUE_NORMAL << 28 | 0x8u << 0;

    // configure & enable DMA channel 0 to trigger upon spi0's TX DREQ & wrap transfer 16 halfword-sized data packets
    dma_hw->ch[ssd_dma_channel].ctrl_trig = 0x0;
    uint32_t temp = DREQ_SPI0_TX << 17 | 0 << 13 | 4 << 8 | 1 << 4 | DMA_CH0_CTRL_TRIG_DATA_SIZE_VALUE_SIZE_HALFWORD << 2 | DMA_CH0_CTRL_TRIG_EN_BITS << 0;
    dma_hw->ch[ssd_dma_channel].ctrl_trig = temp;
}

void ssd_init_pio_dma() {
    PIO pio = pio1;
    uint sm = pio_claim_unused_sm(pio, true);

    // Build a 4-instruction program:
    // side-set pins: bit 0 = SCK, bit 1 = CSn (must be consecutive GPIOs if using 2-bit sideset,
    // OR use SET pin for CSn and 1-bit SIDESET for SCK so CSn can be ANY pin!)
    uint16_t prog[5];
    prog[0] = pio_encode_set(pio_pins, 1) | pio_encode_sideset(1, 0);          // CSn = 1, SCK = 0
    prog[1] = pio_encode_pull(false, true) | pio_encode_sideset(1, 0);         // Pull 16-bit word
    prog[2] = pio_encode_set(pio_pins, 0) | pio_encode_sideset(1, 0);          // CSn = 0, SCK = 0
    prog[3] = pio_encode_out(pio_pins, 1) | pio_encode_sideset(1, 0);          // Shift 1 bit, SCK = 0
    prog[4] = pio_encode_jmp_not_osre(3) | pio_encode_sideset(1, 1);           // Loop 16x with SCK = 1

    struct pio_program program = {
        .instructions = prog,
        .length = 5,
        .origin = -1,
    };
    uint offset = pio_add_program(pio, &program);

    pio_sm_config c = pio_get_default_sm_config();
    sm_config_set_wrap(&c, offset, offset + 4);
    sm_config_set_out_pins(&c, PIN_7SEG_TX, 1);
    sm_config_set_set_pins(&c, PIN_7SEG_CSn, 1);      // ANY GPIO pin for CSn!
    sm_config_set_sideset_pins(&c, PIN_7SEG_SCK);     // ANY GPIO pin for SCK!
    sm_config_set_sideset(&c, 1, false, false);
    sm_config_set_out_shift(&c, false, false, 16);    // MSB-first, 16-bit threshold
    sm_config_set_fifo_join(&c, PIO_FIFO_JOIN_TX);
    sm_config_set_clkdiv(&c, 150.0f);                 // 150 MHz / 150 = 1 MHz PIO clock (~500 kHz SCK)

    pio_gpio_init(pio, PIN_7SEG_TX);
    pio_gpio_init(pio, PIN_7SEG_SCK);
    pio_gpio_init(pio, PIN_7SEG_CSn);
    pio_sm_set_consecutive_pindirs(pio, sm, PIN_7SEG_TX, 1, true);
    pio_sm_set_consecutive_pindirs(pio, sm, PIN_7SEG_SCK, 1, true);
    pio_sm_set_consecutive_pindirs(pio, sm, PIN_7SEG_CSn, 1, true);

    pio_sm_init(pio, sm, offset, &c);
    pio_sm_set_enabled(pio, sm, true);

    // Point your existing endless DMA channel 0 to PIO TX FIFO instead of spi0!
    dma_hw->ch[ssd_dma_channel].read_addr = (io_rw_32)msg;
    dma_hw->ch[ssd_dma_channel].write_addr = (io_rw_32)&pio->txf[sm];
    dma_hw->ch[ssd_dma_channel].transfer_count = (DMA_CH0_TRANS_COUNT_MODE_VALUE_ENDLESS << 28) | 8u;
    dma_hw->ch[ssd_dma_channel].ctrl_trig = (pio_get_dreq(pio, sm, true) << 17)

                            | (0 << 13) | (4 << 8) | (1 << 4)
                            | (DMA_CH0_CTRL_TRIG_DATA_SIZE_VALUE_SIZE_HALFWORD << 2)
                            | (DMA_CH0_CTRL_TRIG_EN_BITS << 0);
}

extern char font[]; // Font mapping for 7-segment display

void ssd_set_msg(char message[8]) {
    int dp_found = 0;
    int out_idx = 0;
    for (int i = 0; i < 9 && message[i] != '\0'; i++) {
        if (message[i] == '.') {
            if (dp_found) {
                continue; // Ignore additional decimal points
            }
            if (out_idx > 0) {
                //msg[out_idx - 1] |= (1 << (7 + 8)); // Set decimal point bit
                msg[out_idx - 1] |= (1 << (7)); // Set decimal point bit
            }
            dp_found = 1;
        } else {
            uint16_t seg = font[(unsigned char)message[i]];
            // Insert position bits at bits 8-10
            seg |= (out_idx & 0x7) << 8;
            msg[out_idx] = seg;
            out_idx++;
        }
    }
    // Clear remaining digits if message shorter than 8
    for (; out_idx < 8; out_idx++) {
        msg[out_idx] = (out_idx); // Only position bits, blank char
    }


    static int idx = 0;
    gpio_put(PIN_7SEG_CSn, 1);
    spi_write16_blocking(spi0, msg + idx, 1);
    gpio_put(PIN_7SEG_CSn, 0);
    idx = (idx + 1) % 8;
}

char ssd_msg[10];

void ssd_disp_freq(float freq) {
    int exp_true = log10(freq);
    if (exp_true < 0) exp_true = 0;
    int exp_vis = 3 * (exp_true / 3);
    double mantissa = freq / pow(10, exp_vis);
    snprintf(ssd_msg, sizeof(ssd_msg), "%4.*fE%dHZ", 3 - (exp_true % 3), mantissa, exp_vis);
    ssd_set_msg(ssd_msg);
}

void ssd_disp_period(float period) {
    int exp_true, exp_vis;
    double mantissa;
    if (period != 0) {
        exp_true = log10(period);
        exp_vis = 3 * (exp_true / 3);
        mantissa = period / pow(10, exp_vis);
    } else {
        exp_true = 0;
        exp_vis = 0;
        mantissa = 0;
    }
    snprintf(ssd_msg, sizeof(ssd_msg), "%4.*fE%dnS", 3 - (exp_true % 3), mantissa, exp_vis);
    ssd_set_msg(ssd_msg);
}

void ssd_disp_duty_cycle(float duty_cycle) {
    snprintf(ssd_msg, sizeof(ssd_msg), "%6.2f %% ", duty_cycle);
    ssd_set_msg(ssd_msg);
}

void ssd_clear() {
    snprintf(ssd_msg, sizeof(ssd_msg), "        ");
    ssd_set_msg(ssd_msg);
}

void ssd_disp_calc(bool display, void* channel_stats, bool is_analog) {
    //printf("s\n");
    
    if (/*!display || */channel_stats == NULL) {
        printf("NULL\n");
        ssd_clear();
        return;
    }

    //printf("disp_calc = %d", disp_calc);

    switch (disp_calc) {
        default:
            break;
        case DISPCALC_FREQ:
            ssd_disp_freq(is_analog ? ((Meas*)channel_stats)->freq_hz : ((ch_stats*)channel_stats)->freq);
            printf("%f, %c\n", ((ch_stats*)channel_stats)->freq, is_analog ? 'T' : 'F');
            break;
        case DISPCALC_PERIOD:
            ssd_disp_period(is_analog ? ((Meas*)channel_stats)->period_s * 1e9 : ((ch_stats*)channel_stats)->period);
            break;
        case DISPCALC_DUTYCYCLE:
            if (!is_analog)
                ssd_disp_duty_cycle(((ch_stats*)channel_stats)->duty_cycle);
            else
                ssd_clear();
            break;
    }
}

// 7-SEGMENT DISPLAY //

//////////////////////////////////////////////////////////////////////////////

// KEYPAD //

int keypad_col = -1;
bool keypad_state[16] = {0};
const char keypad_keymap[17] = "><v^Y9630852X741"; // [< left], [> right], [v down], [^ up], [Y yes/checkmark], [X no/x]

KeyEvents kev = {
    .head = 0, 
    .tail = 0 
};

// initializes input GPIO keypad row pins & output GPIO keypad col pins
void keypad_init_pins() {
    uint32_t mask = 0xfu << PIN_KEYPAD_ROW4; //mask defined to target row pins

    // set pins to output disabled (enable input)
    sio_hw->gpio_oe_clr |= mask;

    // clear pins' output values
    sio_hw->gpio_clr |= mask;

    // iterate through row pins
    for (int i = PIN_KEYPAD_ROW4; i < PIN_KEYPAD_ROW4 + 4; i ++) {
        // set input enable on & output disable off
        *(io_rw_32 *) hw_xor_alias_untyped((volatile void *) &pads_bank0_hw->io[i]) = (pads_bank0_hw->io[i] ^ PADS_BANK0_GPIO0_IE_BITS) & (PADS_BANK0_GPIO0_IE_BITS | PADS_BANK0_GPIO0_OD_BITS);
        // set the pins' output functions to SIO
        io_bank0_hw->io[i].ctrl = GPIO_FUNC_SIO << IO_BANK0_GPIO0_CTRL_FUNCSEL_LSB;
        // remove the pins' pad isolation
        *(io_rw_32 *) hw_clear_alias_untyped((volatile void *) &pads_bank0_hw->io[i]) = PADS_BANK0_GPIO0_ISO_BITS;
    }

    mask = 0xfu << PIN_KEYPAD_COL4; //mask defined to target col pins

    // set pins to output enabled
    sio_hw->gpio_oe_set |= mask;

    // clear pins' output values
    sio_hw->gpio_clr |= mask;

    // iterate through col pins
    for (int i = PIN_KEYPAD_COL4; i < PIN_KEYPAD_COL4 + 4; i++) {
        // set input enable on & output disable off
        *(io_rw_32 *) hw_xor_alias_untyped((volatile void *) &pads_bank0_hw->io[i]) = (pads_bank0_hw->io[i] ^ PADS_BANK0_GPIO0_IE_BITS) & (PADS_BANK0_GPIO0_IE_BITS | PADS_BANK0_GPIO0_OD_BITS);
        // set the pins' output functions to SIO
        io_bank0_hw->io[i].ctrl = GPIO_FUNC_SIO << IO_BANK0_GPIO0_CTRL_FUNCSEL_LSB;
        // remove the pins' pad isolation
        *(io_rw_32 *) hw_clear_alias_untyped((volatile void *) &pads_bank0_hw->io[i]) = PADS_BANK0_GPIO0_ISO_BITS;
    }
}

void keypad_init_timer() {
    // enable the interrupt for Alarm0
    *(io_rw_32 *) hw_set_alias_untyped((volatile void *) &timer1_hw->inte) = 1u << 0;

    // set the Alarm0 IRQ handler
    irq_set_exclusive_handler(TIMER1_IRQ_0, keypad_drive_col);

    // enable Timer0 IRQ 0
    nvic_hw->icpr[TIMER1_IRQ_0 / 32] = 1u << (TIMER1_IRQ_0 % 32);
    nvic_hw->iser[TIMER1_IRQ_0 / 32] = 1u << (TIMER1_IRQ_0 % 32);

    // write the time to fire Alarm0 (1s)
    timer1_hw->alarm[0] = (uint32_t) (timer1_hw->timerawl + 1000000);

    // enable the interrupt for Alarm1
    *(io_rw_32 *) hw_set_alias_untyped((volatile void *) &timer1_hw->inte) = 1u << 1;
    
    // set the Alarm1 IRQ handler
    irq_set_exclusive_handler(TIMER1_IRQ_1, keypad_isr);

    // enable Timer0 IRQ 1
    nvic_hw->icpr[TIMER1_IRQ_1 / 32] = 1u << (TIMER1_IRQ_1 % 32);
    nvic_hw->iser[TIMER1_IRQ_1 / 32] = 1u << (TIMER1_IRQ_1 % 32);
    
    // write the time to fire Alarm1 (1.01s)
    timer1_hw->alarm[1] = (uint32_t) (timer1_hw->timerawl + 1010000);
}

// drives the GPIO keypad col pins in sequence
void keypad_drive_col() {
    // acknowledge Alarm0's IRQ
    *(io_rw_32 *) hw_clear_alias_untyped((volatile void *) &timer1_hw->intr) = 1u << 0;

    // increment the column pin, looping 3->0
    keypad_col = (keypad_col + 1) % 4;

    // toggle column pins 6–9 off but the column pin defined by col on
    sio_hw->gpio_togl = (sio_hw->gpio_in | 1u << (keypad_col + PIN_KEYPAD_COL4)) & (0xfu << PIN_KEYPAD_COL4);

    // write the new time to fire Alarm0 (25ms)
    timer1_hw->alarm[0] = (uint32_t) (timer1_hw->timerawl + 25000);
}

// returns the GPIO input from row pins
uint8_t keypad_read_rows() {
    return (sio_hw->gpio_in >> PIN_KEYPAD_ROW4) & 0xfu;
}

// identifies & prints(step 2)/pushes(step 3) the key that was recently pressed
void keypad_isr() {
    // acknowledge Alarm1's IRQ
    *(io_rw_32 *) hw_clear_alias_untyped((volatile void *) &timer1_hw->intr) = 1u << 1;

    // read the row inputs for the currently active column
    uint16_t row_in = keypad_read_rows();

    // for each row pin 2–5, record & push any changes in pressed/released states
    for (int i = 0; i < 4; i++)
        if ((row_in >> i & 1u) ^ keypad_state[keypad_col * 4 + i]) {
            keypad_state[keypad_col * 4 + i] = !keypad_state[keypad_col * 4 + i];
            key_push((uint16_t)keypad_state[keypad_col * 4 + i] << 8 | keypad_keymap[keypad_col * 4 + i]);
            //printf("%c", keypad_keymap[keypad_col * 4 + i]);
        }

    // write the new time to fire Alarm1 (25ms)
    timer1_hw->alarm[1] = (uint32_t) (timer1_hw->timerawl + 25000);
}

// KEYPAD //

//////////////////////////////////////////////////////////////////////////////

// SD CARD //

size_t uint32_array_to_str(const uint32_t *words, size_t num_words, char *out_str, size_t out_size, bool msb_first) {
    size_t required_size = (num_words * 32) + 1;
    if (words == NULL || out_str == NULL || out_size < required_size) {
        if (out_str != NULL && out_size > 0) {
            out_str[0] = '\0';
        }
        return 0;
    }

    size_t pos = 0;
    for (size_t i = 0; i < num_words; i++) {
        uint32_t w = words[i];
        if (msb_first) {
            for (int bit = 31; bit >= 0; bit--) {
                out_str[pos++] = ((w >> bit) & 1u) ? '-' : '_';
            }
        } else {
            for (int bit = 0; bit < 32; bit++) {
                out_str[pos++] = ((w >> bit) & 1u) ? '-' : '_';
            }
        }
    }

    //out_str[pos] = '\0';
    return pos;
}

void write_to_sd_card(uint32_t* buf, int length, char* file, uint ch_num){
    FIL fil;        /* File object */
    char line[5+4*32+3]; /* Line buffer */
    FRESULT fr;     /* FatFs return code */
    fr = f_open(&fil, file, FA_WRITE|FA_OPEN_APPEND);

    int len = 4*32;
    //line = (char*)buf;
    line[0] = 'C';
    line[1] = 'H';
    line[2] = (char)('1' + ch_num);
    line[3] = ':';
    line[4] = ' ';
    uint32_array_to_str(buf, 4, line+5, len+1, false);
    line[5+4*32+3-3] = '\n';
    line[5+4*32+3-2] = (ch_num == 3) ? '\n' : ' ';
    line[5+4*32+3-1] = '\0';

    if (line[5+4*32+3-1] == '\004') //'004' = end of transmission / end of string
        len -= 1;
    UINT wlen;
    fr = f_write(&fil, (BYTE*)line, len, &wlen);
    if (fr)
        print_error(fr, file);

    f_close(&fil);
}

// SD CARD //

//////////////////////////////////////////////////////////////////////////////

// LEDs //

void leds_init() {
    gpio_init(PIN_LED_YELLOW);
    gpio_init(PIN_LED_GREEN);
    gpio_init(PIN_LED_BLUE);
    gpio_init(PIN_LED_RED);

    gpio_set_dir(PIN_LED_YELLOW, true);
    gpio_set_dir(PIN_LED_GREEN,  true);
    gpio_set_dir(PIN_LED_BLUE,   true);
    gpio_set_dir(PIN_LED_RED,    true);

    gpio_put(PIN_LED_YELLOW, 0);
    gpio_put(PIN_LED_GREEN,  0);
    gpio_put(PIN_LED_BLUE,   0);
    gpio_put(PIN_LED_RED,    0);
}

void leds_write(uint8_t led_on_mask) {
    gpio_put(PIN_LED_YELLOW, (led_on_mask >> 0) & 1u);
    gpio_put(PIN_LED_GREEN,  (led_on_mask >> 1) & 1u);
    gpio_put(PIN_LED_BLUE,   (led_on_mask >> 2) & 1u);
    gpio_put(PIN_LED_RED,    (led_on_mask >> 3) & 1u);
}

// LEDs //