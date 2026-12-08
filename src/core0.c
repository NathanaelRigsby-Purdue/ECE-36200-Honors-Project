#include "core0.h"

const uint32_t sample_pins[] = { 35, 36, 37, 38 };

/*
* CORE 0 FUNCTIONS 
* Read from a buffer -> calculate parameters
* change flags 
* Mssg other core using doorbell
*/

//////////////////////////////////////////////////////////////////////////////
uint core0_cur_buf = 1;                                
volatile bool pending_core0 = false;   
static volatile bool print = false;        
bool volatile core1_stop_req = false;
bool volatile core1_has_stopped = false;
//////////////////////////////////////////////////////////////////////////////

// handle a doorbell by setting pending flag to true, when core 1 rings core0's doorbell sets penging flag on core0 to true 
// when core0 pending set to true, core1 finished writting to buffer

void doorbell_isr(void) {
    if (get_core_num() == 0) {
        multicore_doorbell_clear_current_core(DOORBELL_NUM_CORE1_TO_CORE0);
        pending_core0 = true; //core1 done writting to buffer
    } else {
        multicore_doorbell_clear_current_core(DOORBELL_NUM_CORE0_TO_CORE1);
        pending_core1 = true; //core0 done reading from buffer 
    }
}

//initialize doorbell DOORBELL_NUM_CORE1_TO_CORE0
static void init_doorbell() {
    multicore_doorbell_clear_current_core(DOORBELL_NUM_CORE1_TO_CORE0); //clear in case there were any left over doorbells
    irq_set_exclusive_handler(SIO_IRQ_BELL, doorbell_isr);
    irq_set_enabled(SIO_IRQ_BELL, true);
}

// sets print flag to true every 0.5 sec 
void print_irq(){
    // acknowledge the interrupt for ALARM0 on TIMER0
    hw_set_bits(&timer_hw->intr, 1u << 0);

    //set print var to true
    print = true; 

    // reinitialize TIMER0 to fire ALARM0 after PRINT_TIME_US us
    hardware_alarm_set_target(0, timer_hw->timerawl + PRINT_TIME_US);
}

// initalizes alarm 0 in timer 0 for print 
void init_print_timer() {
    // initializes the timer to sample the pin at regular intervals use for print statement
    // enable ALARM0 in TIMER0
    hw_set_bits(&timer0_hw->inte, 1u << 0);

    // set up the sample_pin_irq handler
    irq_set_exclusive_handler(TIMER0_IRQ_0, print_irq);

    // enable TIMER0's IRQ 0
    irq_set_enabled(TIMER0_IRQ_0, true);

    // initialize TIMER0 to fire ALARM0 after 1 second
    hardware_alarm_set_target(0, timer_hw->timerawl + PRINT_TIME_US);
}

//add if analog or digital core 
void digital_main(){
    core0_cur_buf = 1;
    pending_core0 = false;
    print = false;

    //stdio_init_all();

    init_print_timer();
    init_doorbell();

    multicore_launch_core1(digital_main_core1);

    /*mount(0, NULL); //mount the sd card
    char file[24];
    snprintf(file, sizeof(file), "S67.txt");
    printf("\n%s\n", file);*/

    uart_config uart_type = {
        .baud = 1000000,
        .data_size = 8,
        .parity = UART_PARITY_NONE,
        .stop = 1
    };

    buf_stats stats[2];
    static uint32_t mini_bufs0[NUM_SAMPLE_PINS][BUF_LEN / NUM_SAMPLE_PINS] = {0};
    static uint32_t mini_bufs1[NUM_SAMPLE_PINS][BUF_LEN / NUM_SAMPLE_PINS] = {0};

    disp_init_channels();
    disp_init_channel(0, true, false, mini_bufs0[0], mini_bufs1[0], 35);
    disp_init_channel(1, false, false, mini_bufs0[1], mini_bufs1[1], 36);
    disp_init_channel(2, false, false, mini_bufs0[2], mini_bufs1[2], 37);
    disp_init_channel(3, false, false, mini_bufs0[3], mini_bufs1[3], 38);
    LCD_Clear(BLACK);
    disp_info_all();
    disp_mode = DISPMODE_ALL;

    while (true) {
        if (disp_mode == DISPMODE_LOGO) {
            irq_set_enabled(TIMER0_IRQ_0, false);
            irq_remove_handler(TIMER0_IRQ_0, print_irq);
            
            irq_set_enabled(SIO_IRQ_BELL, false);
            irq_remove_handler(SIO_IRQ_BELL, doorbell_isr);
            
            return;
        }

        leds_write((display_channels[0].is_enabled << 0) | (display_channels[1].is_enabled << 1) | (display_channels[2].is_enabled << 2) | (display_channels[3].is_enabled << 3));
        process_nav_input();

        if (pending_core0){
            pending_core0 = false;

            //allow swapping!
            core0_cur_buf ^= 1;
            multicore_doorbell_set_other_core(DOORBELL_NUM_CORE0_TO_CORE1);
        }

        if (print){
            print = false;
    
            //put things to print/display here
            // PRINT THIS

            CoreDebug -> DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
            DWT -> CYCCNT = 0;
            DWT -> CTRL |= DWT_CTRL_CYCCNTENA_Msk;

            uint t0 = DWT -> CYCCNT;

            update_buf_stats(&buf[core0_cur_buf], &stats[core0_cur_buf], (core0_cur_buf == 1) ? mini_bufs1 : mini_bufs0);
            for (int i = 0; i < 4; i++) {
                printf("CH%d Period: %.9f ns, Frequency: %.3f Hz, Duty Cycle: %.2f%%\n", 
                    i,
                    stats[core0_cur_buf].ch[i].period,
                    stats[core0_cur_buf].ch[i].freq,
                    stats[core0_cur_buf].ch[i].duty_cycle
                );
                //write_to_sd_card((core0_cur_buf == 1) ? mini_bufs1[i] : mini_bufs0[i], BUF_LEN / NUM_SAMPLE_PINS, file, i);
            }

            simulate_nav(core0_cur_buf);

            //ssd_disp_calc(display_channels[(selected_ch < CH_1 || selected_ch > CH_4) ? CH_1 : selected_ch].is_enabled, &(stats[core0_cur_buf].ch[(selected_ch < CH_1 || selected_ch > CH_4) ? CH_1 : selected_ch]), false);
            ssd_disp_calc(display_channels[(selected_ch < CH_1 || selected_ch > CH_4) ? CH_1 : selected_ch].is_enabled, &(stats[core0_cur_buf].ch[(selected_ch < CH_1 || selected_ch > CH_4) ? CH_1 : selected_ch]), false);

            uint32_t cycles = DWT -> CYCCNT - t0;
            double seconds = (double) cycles / 150e6;
            printf("Cycles: %lu (%.4f us)\n", cycles, seconds * 1e6);

            // update_buf_stats(&buf[core0_cur_buf], &stats[core0_cur_buf], (core0_cur_buf == 1) ? mini_bufs1 : mini_bufs0);
            // for (int i = 0; i < 4; i++) {
            //     printf("CH%d Period: %.9f ns, Frequency: %.3f Hz, Duty Cycle: %.2f%%\n", 
            //         i,
            //         stats[core0_cur_buf].ch[i].period,
            //         stats[core0_cur_buf].ch[i].freq,
            //         stats[core0_cur_buf].ch[i].duty_cycle
            //     );
            //     //write_to_sd_card((core0_cur_buf == 1) ? mini_bufs1[i] : mini_bufs0[i], BUF_LEN / NUM_SAMPLE_PINS, file, i);
            // }

            // simulate_nav(core0_cur_buf);

            // ssd_disp_calc(display_channels[(selected_ch < CH_1 || selected_ch > CH_4) ? CH_1 : selected_ch].is_enabled, &(stats[core0_cur_buf].ch[(selected_ch < CH_1 || selected_ch > CH_4) ? CH_1 : selected_ch]), false);
            //ssd_disp_freq(stats[core0_cur_buf].ch[(selected_ch < CH_1 || selected_ch > CH_4) ? CH_1 : selected_ch].freq);
            //printf("%c\n", display_channels[(selected_ch < CH_1 || selected_ch > CH_4) ? CH_1 : selected_ch].is_enabled ? 'T' : 'F');
            //ssd_clear();

            //uart_logic_analyzer()
        }
    }
    for(;;);   
}

//===================================================
// ANALOG DEF, CORE 1 AND 0
//===================================================

// analog variables
//////////////////////////////////////////////////////////////////////////////
static int16_t analog_buf[2][ANALOG_SAMPLES];
static volatile uint32_t buf_time_us[2];
static volatile bool     buf_full[2]; // true = owned by core 0

static int16_t wave_snapshot[ANALOG_SAMPLES];
static bool    wave_valid;

static int dma_chan;

// Latest measurements
static Meas meas;

bool scope_get_measurements(float *freq_hz, float *period_s, float *avg_v)
{
    if (!meas.valid) return false;
    *freq_hz  = meas.freq_hz;
    *period_s = meas.period_s;
    *avg_v    = meas.avg_v;
    return true;
}

// Copies the latest waveform (raw 12-bit ADC counts, int16) into dst
// Returns the number of bytes copied, or 0 if no capture exists yet
size_t scope_get_waveform(void *dst, size_t max_bytes)
{
    if (!wave_valid || max_bytes < sizeof(wave_snapshot)) return 0;
    memcpy(dst, wave_snapshot, sizeof(wave_snapshot));
    return sizeof(wave_snapshot);
}

float scope_get_sample_rate_hz(void)
{
    return (float)SAMPLE_RATE_HZ;
}

// core 1 - sampling
//////////////////////////////////////////////////////////////////////////////
static void init_adc_freerun(void)
{
    adc_run(false);
    adc_init();
    adc_gpio_init(ADC_PIN);
    adc_select_input(ADC_CHANNEL);
    adc_fifo_setup(true, true, 1, false, false); // DREQ enabled
    adc_fifo_drain();
    adc_set_clkdiv(0); // 500 kS/s
    dma_chan = dma_claim_unused_channel(true);
}

void analog_main_core1(void)
{
    init_adc_freerun();
    dma_channel_config cfg = dma_channel_get_default_config(dma_chan);
    channel_config_set_transfer_data_size(&cfg, DMA_SIZE_16);
    channel_config_set_read_increment(&cfg, false);
    channel_config_set_write_increment(&cfg, true);
    channel_config_set_dreq(&cfg, DREQ_ADC);

    enum { M_STOP, M_RUN, M_SINGLE } mode = M_RUN; // start free-running
    scope_ctrl_set_state(ACQ_RUNNING);
    int cur = 0;

    while (!core1_stop_req) {
        // 1. Commands from core 0, handled only between captures
        scope_cmd_t c;
        while (scope_ctrl_poll(&c)) {
            switch (c) {
            case CMD_RUN:    mode = M_RUN;    scope_ctrl_set_state(ACQ_RUNNING); break;
            case CMD_STOP:   mode = M_STOP;   scope_ctrl_set_state(ACQ_STOPPED); break;
            case CMD_SINGLE: mode = M_SINGLE; scope_ctrl_set_state(ACQ_ARMED);   break;
            }
        }

        // 2. Idle if stopped, or if core 0 still owns the buffer we want to fill
        if (mode == M_STOP || buf_full[cur]) {
            sleep_us(100);
            continue;
        }

        // 3. Capture one buffer (a STOP received now takes effect after this)
        adc_run(false);
        adc_fifo_drain();
        dma_channel_configure(dma_chan, &cfg, analog_buf[cur], &adc_hw->fifo,
                              ANALOG_SAMPLES, true);
        uint32_t t0 = timer_hw->timerawl;
        adc_run(true);
        dma_channel_wait_for_finish_blocking(dma_chan);
        buf_time_us[cur] = timer_hw->timerawl - t0;
        adc_run(false);

        // 4. Hand the finished buffer to core 0
        bool was_single = (mode == M_SINGLE);
        __dmb();
        buf_full[cur] = true;
        uint32_t msg = (uint32_t)cur | (was_single ? SINGLE_FLAG : 0);
        while (!multicore_fifo_wready() && !core1_stop_req) {
            tight_loop_contents();
        }
        if (core1_stop_req) break;
        multicore_fifo_push_blocking(msg);
        cur ^= 1;

        if (was_single) mode = M_STOP;// state becomes DONE when core 0 has measured it
    }

    adc_run(false);
    dma_channel_abort(dma_chan);
    dma_channel_unclaim(dma_chan);
    adc_fifo_drain();
    scope_ctrl_set_state(ACQ_STOPPED);

    core1_has_stopped = true;
    while (true) {
        tight_loop_contents();
    }
}


// core 0 - calculations
//////////////////////////////////////////////////////////////////////////////
static float calc_freq_analog(int16_t *voltages)
{
    static float fft_input[ANALOG_SAMPLES];
    static float fft_output[ANALOG_SAMPLES];
    static float magnitudes[ANALOG_SAMPLES / 2];
    static arm_rfft_fast_instance_f32 fft_handler;
    static bool fft_ready = false;

    if (!fft_ready) {// initialize the FFT instance 
        arm_rfft_fast_init_f32(&fft_handler, ANALOG_SAMPLES);
        fft_ready = true;
    }

    arm_q15_to_float(voltages, fft_input, ANALOG_SAMPLES);
    arm_rfft_fast_f32(&fft_handler, fft_input, fft_output, 0);
    arm_cmplx_mag_f32(fft_output, magnitudes, ANALOG_SAMPLES / 2);

    float max_value;
    uint32_t dominant_index;
    arm_max_f32(&magnitudes[1], (ANALOG_SAMPLES / 2) - 1, &max_value, &dominant_index);
    dominant_index += 1; // skipped bin 0 (DC)

    return ((float)dominant_index * SAMPLE_RATE_HZ) / (float)ANALOG_SAMPLES;
}

static float average_voltage(int16_t *voltages)
{
    float temp = 0;
    for (int i = 0; i < ANALOG_SAMPLES; i++) {
        temp += voltages[i] / (float)(1 << 12) * 3.3f;
    }
    return temp / ANALOG_SAMPLES;
}

static void process_buffer(uint32_t msg)
{
    uint32_t idx = msg & 0xFFu;
    bool was_single = (msg & SINGLE_FLAG) != 0;
    int16_t *b = analog_buf[idx];

    float f = calc_freq_analog(b);
    tud_task(); // keep USB alive between the heavy steps
    float v = average_voltage(b);

    meas.freq_hz  = f;
    meas.period_s = (f > 0.0f) ? (1.0f / f) : 0.0f;
    meas.avg_v    = v;
    meas.valid    = true;

    memcpy(wave_snapshot, b, sizeof(wave_snapshot));   // ADDED (waveform)
    wave_valid = true;

    __dmb();
    buf_full[idx] = false;// give the buffer back to core 1
    if (was_single) scope_ctrl_set_state(ACQ_DONE);   // captured AND measured
}

void analog_main(void){
    //stdio_uart_init(); // NOT stdio_init_all(), bc of USB
    scope_ctrl_init(); // must happen before core 1 starts
    buf_full[0] = false;
    buf_full[1] = false;
    wave_valid = false;
    meas.valid = false;
    multicore_fifo_drain();
    multicore_launch_core1(analog_main_core1);

    disp_init_channels();
    disp_init_channel(0, true, true, analog_buf[0], analog_buf[1], 44);
    LCD_Clear(BLACK);
    disp_info_all();
    disp_mode = DISPMODE_ALL;

#if ANALOG_DEBUG_PRINT
    absolute_time_t next_print = get_absolute_time();
#endif

    for (;;) {
        if (disp_mode == DISPMODE_LOGO) return;

        leds_write((display_channels[0].is_enabled << 0) | (display_channels[1].is_enabled << 1) | (display_channels[2].is_enabled << 2) | (display_channels[3].is_enabled << 3));
        process_nav_input();

        tud_task(); // USB must be serviced constantly
        usbtmc_app_task_iter(); // parse commands / start responses

        if (multicore_fifo_rvalid()) { // non-blocking: never park core 0
            uint32_t msg = multicore_fifo_pop_blocking();
            uint32_t idx = msg & 0xFFu;
            process_buffer(msg);

            //ANALOG DISPLAY GOES HERE I BELIEVE
            simulate_nav(idx);
            ssd_disp_calc(display_channels[selected_ch].is_enabled, (selected_ch == CH_1 || selected_ch == CH_NONE) ? &meas : NULL, true);
        }

#if ANALOG_DEBUG_PRINT
        if (absolute_time_diff_us(get_absolute_time(), next_print) <= 0) {
            next_print = make_timeout_time_ms(500);
            printf("Freq %.2f Hz  Period %.6f s  Avg %.3f V\n",
                   meas.freq_hz, meas.period_s, meas.avg_v);
        }
#endif
    }
}

int choose_mode_terminal(void) {
    printf("Type 'd' or 'a' for analog or digital sampling (in 5 s): ");
    fflush(stdout);
    int c = getchar_timeout_us(5 * 1000 * 1000);   // PICO_ERROR_TIMEOUT if nothing typed

    if (c == 'd' || c == 'D') { 
        printf("digital\n"); 
        return 1; //digital selected 
    }
    else if (c == 'a' || c == 'A') { 
        printf("analog\n"); 
        return 2; //analog selected 
    }
    return 0;        
}

int choose_mode_keypad(void) {
    uint16_t value;
    while (key_pop(&value) || !(value == ((1 << 8) | '1') || value == ((1 << 8) | '2')));
    if (value == ((1 << 8) | '1')) return 1;
    else return 2;
}

int main(void) {
    stdio_uart_init();
    tud_init(BOARD_TUD_RHPORT);

    setbuf(stdout, NULL);

    // Rotary Encoders
    rotenc_init();
    rotenc_init_irq();
    // 7-Segment Display
    ssd_init_spi();
    ssd_init_pio_dma();
    // TFT LCD Display
    tftlcd_init_spi();
    tftlcd_init();
    // LEDs
    leds_init();
    // Keypad
    keypad_init_pins();
    keypad_init_timer();
    // SD Card
    //sd_uart_init();
    //sd_uart_init_irq();
    //init_sdcard_io();

    init_user_input(&core0_cur_buf);
    disp_init_channels();
    simulate_nav();

    while (true) {
        int mode = 0;
        while (mode == 0) mode = choose_mode_keypad();//choose_mode_terminal();
        switch (mode) {
            case 1: default:
                printf("digital\n");
                digital_main();
                break;
            case 2:
                printf("analog\n");
                analog_main();
                break;
        }
        core1_stop_req = true;
        while (!core1_has_stopped) {
            multicore_fifo_drain();
            tight_loop_contents();
        }
        multicore_reset_core1();
        printf("returned\n");
        core1_stop_req = false;
        core1_has_stopped = false;
    }

    for (;;) tight_loop_contents();
}