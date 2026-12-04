// //ONLY INCLUDE WHAT WE NEED
// #include <stdio.h>
// #include <stdbool.h>
// #include "pico/stdlib.h"
// #include "hardware/timer.h"
// #include "hardware/irq.h"
// #include "pico/multicore.h"
// #include "parameters.h"
// #include "shared_buf.h" //this is where the shared buffers are defined
// #include "core1.h" // links core1.c to core0.c
// #include "process_funcs.h"
// #include "peripherals.h"
// #include <math.h>

// //analog includes 
// #include "hardware/adc.h"
// #include "hardware/dma.h"
// #include "analog.h"
// #include "arm_math.h"
// #include "tusb.h"
// #include "usbtmc_app.h"
// #include "USB_queue_linker.h"


// const uint32_t sample_pins[] = { 35, 36, 37, 38 };
// volatile bool is_digital_mode = false;

// /*
// * CORE 0 FUNCTIONS 
// * Read from a buffer -> calculate parameters  
// * change flags 
// * Mssg other core using doorbell
// */

// //////////////////////////////////////////////////////////////////////////////
// uint core0_cur_buf = 1;                                
// volatile bool pending_core0 = false;   
// static volatile bool print = false;        
// //////////////////////////////////////////////////////////////////////////////

// // handle a doorbell by setting pending flag to true, when core 1 rings core0's doorbell sets penging flag on core0 to true 
// // when core0 pending set to true, core1 finished writting to buffer

// void doorbell_isr(void) {
//     if (get_core_num() == 0) {
//         multicore_doorbell_clear_current_core(DOORBELL_NUM_CORE1_TO_CORE0);
//         pending_core0 = true; //core1 done writting to buffer
//     } else {
//         multicore_doorbell_clear_current_core(DOORBELL_NUM_CORE0_TO_CORE1);
//         pending_core1 = true; //core0 done reading from buffer 
//     }
// }

// //initialize doorbell DOORBELL_NUM_CORE1_TO_CORE0
// static void init_doorbell() {
//     multicore_doorbell_clear_current_core(DOORBELL_NUM_CORE1_TO_CORE0); //clear in case there were any left over doorbells
//     irq_set_exclusive_handler(SIO_IRQ_BELL, doorbell_isr);
//     irq_set_enabled(SIO_IRQ_BELL, true);
// }

// // sets print flag to true every 0.5 sec 
// void print_irq(){
//     // acknowledge the interrupt for ALARM0 on TIMER0
//     hw_set_bits(&timer_hw->intr, 1u << 0);

//     //set print var to true
//     print = true; 

//     // reinitialize TIMER0 to fire ALARM0 after PRINT_TIME_US us
//     hardware_alarm_set_target(0, timer_hw->timerawl + PRINT_TIME_US);
// }

// // initalizes alarm 0 in timer 0 for print 
// void init_print_timer() {
//     // initializes the timer to sample the pin at regular intervals use for print statement
//     // enable ALARM0 in TIMER0
//     hw_set_bits(&timer0_hw->inte, 1u << 0);

//     // set up the sample_pin_irq handler
//     irq_set_exclusive_handler(TIMER0_IRQ_0, print_irq);

//     // enable TIMER0's IRQ 0
//     irq_set_enabled(TIMER0_IRQ_0, true);

//     // initialize TIMER0 to fire ALARM0 after 1 second
//     hardware_alarm_set_target(0, timer_hw->timerawl + PRINT_TIME_US);
// }

// static uint32_t dig_wave_snapshot[DMA_WORD_COUNT];
// static volatile bool dig_wave_valid = false;

// // function for SCPI file (matches scope_get_waveform), new digital wave
// size_t scope_get_digital_waveform(void *dst, size_t max_bytes) {
//     if (!dig_wave_valid || max_bytes < sizeof(dig_wave_snapshot)) return 0;
//     memcpy(dst, dig_wave_snapshot, sizeof(dig_wave_snapshot));
//     return sizeof(dig_wave_snapshot);
// }

// //add if analog or digital core 
// void digital_main(){
//     //stdio_init_all();     //DO NOT CALL W USB 
//     tud_init(BOARD_TUD_RHPORT);
//     stdio_uart_init();
//     scope_ctrl_init();

//     init_print_timer();
//     init_doorbell();
//     rotenc_init();
//     rotenc_init_irq();
//     multicore_launch_core1(digital_main_core1);

//     uart_config uart_type = {
//         .baud = 1000000,
//         .data_size = 8,
//         .parity = UART_PARITY_NONE,
//         .stop = 1
//     };

//     buf_stats stats[2];

//     setbuf(stdout, NULL);

//     sleep_ms(500);

// //     printf("Hello World\n");

    
//     //test_display_wave();

//     tftlcd_init_spi();
//     tftlcd_init();
//     ssd_init_pio_dma();

//     /*uint16_t __attribute__((aligned(16))) msg[8] = {
//         (0) | (0x3F << 8), // seven-segment value of 0
//         (1) | (0x06 << 8), // seven-segment value of 1
//         (2) | (0x5B << 8), // seven-segment value of 2
//         (3) | (0x4F << 8), // seven-segment value of 3
//         (4) | (0x66 << 8), // seven-segment value of 4
//         (5) | (0x6D << 8), // seven-segment value of 5
//         (6) | (0x7D << 8), // seven-segment value of 6
//         (7) | (0x07 << 8), // seven-segment value of 7
//     };*/

//     char msg[10];
        
//     while (true) {
//         //simulate_three_body_problem();
//         //test_display_wave();
//         tud_task(); //sample USB
//         usbtmc_app_task_iter();

//         if (pending_core0){
//             pending_core0 = false;

//             // 1. Copy BEFORE ringing Core 1's doorbell!
//             uint finished_buf = core0_cur_buf ^ 1;
//             memcpy(dig_wave_snapshot, buf[finished_buf].arr, sizeof(dig_wave_snapshot));
//             dig_wave_valid = true;

//             // 2. Now tell Core 1 it is safe to swap and overwrite finished_buf
//             core0_cur_buf = finished_buf;
//             multicore_doorbell_set_other_core(DOORBELL_NUM_CORE0_TO_CORE1);
//         }

//         if (print){
//             print = false;
    
//             //put things to print/display here
//             // PRINT THIS
//             update_buf_stats(&buf[core0_cur_buf], &stats[core0_cur_buf]);
//             printf("CH0 Period: %.4f us, Frequency: %.4f Hz, Duty Cycle: %.4f%%\n", 
//                 stats[core0_cur_buf].ch[0].period, 
//                 stats[core0_cur_buf].ch[0].freq, 
//                 stats[core0_cur_buf].ch[0].duty_cycle
//             );
//             /*printf("CH2 Period: %.4f us, Frequency: %.4f Hz, Duty Cycle: %.4f%%\n", 
//                 stats[core0_cur_buf].ch[2].period, 
//                 stats[core0_cur_buf].ch[2].freq, 
//                 stats[core0_cur_buf].ch[2].duty_cycle
//             );*/
//             //uart_logic_analyzer()

//             int exp_true = log10(stats[core0_cur_buf].ch[0].freq);
//             if (exp_true < 0) exp_true = 0;
//             int exp_vis = 3 * (exp_true / 3);
//             double mantissa = stats[core0_cur_buf].ch[0].freq / pow(10, exp_vis);
//             snprintf(msg, sizeof(msg), "%4.*fE%dHZ", 3 - (exp_true % 3), mantissa, exp_vis);
//             ssd_set_msg(msg);
//         }

//         //display_wave_digital(buf[core0_cur_buf].arr, BUF_LEN);

//     //     /*printf("Rotation: %d, Held: %d\n", rotary_encoder[1].rotation, rotary_encoder[1].held);
//     //     sleep_ms(1000);*/
//     }
//     for(;;);
    
// }

// /*int main343() {
//     stdio_init_all();
//     init_gpio();
//     init_print_timer();
//     init_doorbell();
//     init_rotary_encoders();
//     init_rotary_encoders_irq();
    
//     //init_input_gpio();
//     //init_input_timer();

//     multicore_launch_core1(main_core1);

//     uart_config uart_type = {
//         .baud = 1000000,
//         .data_size = 8,
//         .parity = UART_PARITY_NONE,
//         .stop = 1
//     };

//     buf_stats stats[2];

//     setbuf(stdout, NULL);

//     sleep_ms(500);

// //     printf("Hello World\n");

    
//     //test_display_wave();

//     init_spi_lcdtft_7seg();
//     display_init_dma();
//     lcdtft_init();

//     char msg[10];
//     while (true) {
//         double period_s = 0;
//         static double freq = 0;

//         int exp_true = log10(freq);
//         if (exp_true < 0) exp_true = 0;
//         int exp_vis = 3 * (exp_true / 3);
//         double mantissa = freq / pow(10, exp_vis);
//         snprintf(msg, sizeof(msg), "%4.*fE%dHZ", 3 - (exp_true % 3), mantissa, exp_vis);
//         display_set_msg(msg);
//         //simulate_three_body_problem();
//         //test_display_wave();

//         if (pending_core0){
//             pending_core0 = false;

//             //allow swapping!
//             core0_cur_buf ^= 1;
//             multicore_doorbell_set_other_core(DOORBELL_NUM_CORE0_TO_CORE1);
//         }

//         if (print){
//             print = false;
    
//             //put things to print/display here
//             // PRINT THIS
//             update_buf_stats(&buf[core0_cur_buf], &stats[core0_cur_buf]);
//             printf("CH0 Period: %.4f us, Frequency: %.4f Hz, Duty Cycle: %.4f%%\n", 
//                 stats[core0_cur_buf].ch[0].period, 
//                 stats[core0_cur_buf].ch[0].freq, 
//                 stats[core0_cur_buf].ch[0].duty_cycle
//             );
//             printf("CH2 Period: %.4f us, Frequency: %.4f Hz, Duty Cycle: %.4f%%\n", 
//                 stats[core0_cur_buf].ch[2].period, 
//                 stats[core0_cur_buf].ch[2].freq, 
//                 stats[core0_cur_buf].ch[2].duty_cycle
//             );
//             //uart_logic_analyzer()

//         }

//         display_wave_digital(buf[core0_cur_buf].arr, BUF_LEN);

//     //     printf("Rotation: %d, Held: %d\n", rotary_encoder[1].rotation, rotary_encoder[1].held);
//     //     sleep_ms(1000);
//     }
//     for(;;);
    
//     return 0;
// }*/

// //===================================================
// // ANALOG DEF, CORE 1 AND 0
// //===================================================

// // definitions + variables
// //////////////////////////////////////////////////////////////////////////////
// #define ADC_PIN         44 // GPIO 40-47
// #define ADC_CHANNEL     (ADC_PIN - 40)
// #define ANALOG_SAMPLES  4096 // power of 2; CMSIS RFFT size
// #define SAMPLE_RATE_HZ  500000 // 500 kS/s max
// #define ADC_CLK_HZ      48000000

// #define SINGLE_FLAG     0x100u // tag in the FIFO word: this buffer was a one-shot
// #define ANALOG_DEBUG_PRINT 1 // 1 = print measurements to UART twice a second

// static int16_t analog_buf[2][ANALOG_SAMPLES];
// static volatile uint32_t buf_time_us[2];
// static volatile bool     buf_full[2]; // true = owned by core 0

// static int16_t wave_snapshot[ANALOG_SAMPLES];
// static bool    wave_valid;

// static int dma_chan;

// // Latest measurements
// static struct { float freq_hz; float period_s; float avg_v; bool valid; } meas;

// bool scope_get_measurements(float *freq_hz, float *period_s, float *avg_v)
// {
//     if (!meas.valid) return false;
//     *freq_hz  = meas.freq_hz;
//     *period_s = meas.period_s;
//     *avg_v    = meas.avg_v;
//     return true;
// }

// // Copies the latest waveform (raw 12-bit ADC counts, int16) into dst
// // Returns the number of bytes copied, or 0 if no capture exists yet
// size_t scope_get_waveform(void *dst, size_t max_bytes)
// {
//     if (!wave_valid || max_bytes < sizeof(wave_snapshot)) return 0;
//     memcpy(dst, wave_snapshot, sizeof(wave_snapshot));
//     return sizeof(wave_snapshot);
// }

// float scope_get_sample_rate_hz(void)
// {
//     return (float)SAMPLE_RATE_HZ;
// }

// // core 1 - sampling
// //////////////////////////////////////////////////////////////////////////////
// static void init_adc_freerun(void)
// {
//     adc_init();
//     adc_gpio_init(ADC_PIN);
//     adc_select_input(ADC_CHANNEL);
//     adc_fifo_setup(true, true, 1, false, false);  //DREQ enabled
//     adc_set_clkdiv(0);// 500 kS/s
//     dma_chan = dma_claim_unused_channel(true);
// }

// void analog_main_core1(void)
// {
//     init_adc_freerun();

//     dma_channel_config cfg = dma_channel_get_default_config(dma_chan);
//     channel_config_set_transfer_data_size(&cfg, DMA_SIZE_16);
//     channel_config_set_read_increment(&cfg, false);
//     channel_config_set_write_increment(&cfg, true);
//     channel_config_set_dreq(&cfg, DREQ_ADC);

//     enum { M_STOP, M_RUN, M_SINGLE } mode = M_RUN; // start free-running
//     scope_ctrl_set_state(ACQ_RUNNING);
//     int cur = 0;

//     for (;;) {
//         // 1. Commands from core 0, handled only between captures
//         scope_cmd_t c;
//         while (scope_ctrl_poll(&c)) {
//             switch (c) {
//             case CMD_RUN:    mode = M_RUN;    scope_ctrl_set_state(ACQ_RUNNING); break;
//             case CMD_STOP:   mode = M_STOP;   scope_ctrl_set_state(ACQ_STOPPED); break;
//             case CMD_SINGLE: mode = M_SINGLE; scope_ctrl_set_state(ACQ_ARMED);   break;
//             }
//         }

//         // 2. Idle if stopped, or if core 0 still owns the buffer we want to fill
//         if (mode == M_STOP || buf_full[cur]) {
//             sleep_us(100);
//             continue;
//         }

//         // 3. Capture one buffer (a STOP received now takes effect after this)
//         adc_run(false);
//         adc_fifo_drain();
//         dma_channel_configure(dma_chan, &cfg, analog_buf[cur], &adc_hw->fifo,
//                               ANALOG_SAMPLES, true);
//         uint32_t t0 = timer_hw->timerawl;
//         adc_run(true);
//         dma_channel_wait_for_finish_blocking(dma_chan);
//         buf_time_us[cur] = timer_hw->timerawl - t0;
//         adc_run(false);

//         // 4. Hand the finished buffer to core 0
//         bool was_single = (mode == M_SINGLE);
//         __dmb();
//         buf_full[cur] = true;
//         multicore_fifo_push_blocking((uint32_t)cur | (was_single ? SINGLE_FLAG : 0));
//         cur ^= 1;

//         if (was_single) mode = M_STOP;// state becomes DONE when core 0 has measured it
//     }
// }


// // core 0 - calculations
// //////////////////////////////////////////////////////////////////////////////
// static float calc_freq_analog(int16_t *voltages)
// {
//     static float fft_input[ANALOG_SAMPLES];
//     static float fft_output[ANALOG_SAMPLES];
//     static float magnitudes[ANALOG_SAMPLES / 2];
//     static arm_rfft_fast_instance_f32 fft_handler;
//     static bool fft_ready = false;

//     if (!fft_ready) {// initialize the FFT instance 
//         arm_rfft_fast_init_f32(&fft_handler, ANALOG_SAMPLES);
//         fft_ready = true;
//     }

//     arm_q15_to_float(voltages, fft_input, ANALOG_SAMPLES);
//     arm_rfft_fast_f32(&fft_handler, fft_input, fft_output, 0);
//     arm_cmplx_mag_f32(fft_output, magnitudes, ANALOG_SAMPLES / 2);

//     float max_value;
//     uint32_t dominant_index;
//     arm_max_f32(&magnitudes[1], (ANALOG_SAMPLES / 2) - 1, &max_value, &dominant_index);
//     dominant_index += 1; // skipped bin 0 (DC)

//     return ((float)dominant_index * SAMPLE_RATE_HZ) / (float)ANALOG_SAMPLES;
// }

// static float average_voltage(int16_t *voltages)
// {
//     float temp = 0;
//     for (int i = 0; i < ANALOG_SAMPLES; i++) {
//         temp += voltages[i] / (float)(1 << 12) * 3.3f;
//     }
//     return temp / ANALOG_SAMPLES;
// }

// static void process_buffer(uint32_t msg)
// {
//     uint32_t idx = msg & 0xFFu;
//     bool was_single = (msg & SINGLE_FLAG) != 0;
//     int16_t *b = analog_buf[idx];

//     float f = calc_freq_analog(b);
//     tud_task(); // keep USB alive between the heavy steps
//     float v = average_voltage(b);

//     meas.freq_hz  = f;
//     meas.period_s = (f > 0.0f) ? (1.0f / f) : 0.0f;
//     meas.avg_v    = v;
//     meas.valid    = true;

//     memcpy(wave_snapshot, b, sizeof(wave_snapshot));   // ADDED (waveform)
//     wave_valid = true;

//     __dmb();
//     buf_full[idx] = false;// give the buffer back to core 1
//     if (was_single) scope_ctrl_set_state(ACQ_DONE);   // captured AND measured
// }

// void analog_main(void){
//     stdio_uart_init(); // NOT stdio_init_all(), bc of USB
//     scope_ctrl_init(); // must happen before core 1 starts
//     tud_init(BOARD_TUD_RHPORT);
//     multicore_launch_core1(analog_main_core1);

// #if ANALOG_DEBUG_PRINT
//     absolute_time_t next_print = get_absolute_time();
// #endif

//     for (;;) {
//         tud_task(); // USB must be serviced constantly
//         usbtmc_app_task_iter(); // parse commands / start responses

//         if (multicore_fifo_rvalid()) { // non-blocking: never park core 0
//             process_buffer(multicore_fifo_pop_blocking());
//         }

// #if ANALOG_DEBUG_PRINT
//         if (absolute_time_diff_us(get_absolute_time(), next_print) <= 0) {
//             next_print = make_timeout_time_ms(500);
//             printf("Freq %.2f Hz  Period %.6f s  Avg %.3f V\n",
//                    meas.freq_hz, meas.period_s, meas.avg_v);
//         }
// #endif
//     }
// }

// int choose_mode(void){
//     printf("Type 'd' or 'a' for analog or digital sampling (in 5 s): ");
//     fflush(stdout);
//     int c = getchar_timeout_us(5 * 1000 * 1000); // PICO_ERROR_TIMEOUT if nothing typed
    
//     sleep_ms(5000);
//     printf("\n\n");
//     if (c == 'd' || c == 'D') { 
//         printf("digital\n"); 
//         return 1; //digital selected 
//     }
//     else if (c == 'a' || c == 'A') { 
//         printf("analog\n"); 
//         return 2; //digital selected 
//     }
//     return 0;        
// }

// int main(void)
// {
//     stdio_uart_init();
//     setbuf(stdout, NULL);
//     tud_init(BOARD_TUD_RHPORT);
//     int mode = 0;
//     while (mode == 0) {
//         mode = choose_mode();
//     }
//     if (mode == 1) {
//         is_digital_mode = true;
//         digital_main();
//     } else if (mode == 2) {
//         is_digital_mode = false;
//         analog_main();
//     }
//     for (;;) tight_loop_contents();
// }

//ONLY INCLUDE WHAT WE NEED
#include <stdio.h>
#include <stdbool.h>
#include "pico/stdlib.h"
#include "hardware/timer.h"
#include "hardware/irq.h"
#include "pico/multicore.h"
#include "parameters.h"
#include "shared_buf.h" //this is where the shared buffers are defined
#include "core1.h" // links core1.c to core0.c
#include "process_funcs.h"
#include "peripherals.h"
#include <math.h>

//analog includes 
#include "hardware/adc.h"
#include "hardware/dma.h"
#include "analog.h"
#include "arm_math.h"
#include "tusb.h"
#include "usbtmc_app.h"
#include "USB_queue_linker.h"


const uint32_t sample_pins[] = { 35, 36, 37, 38 };
volatile bool is_digital_mode = false;

// Helper to keep USB alive during delays so enumeration never drops
static void usb_sleep_ms(uint32_t ms) {
    absolute_time_t end = make_timeout_time_ms(ms);
    while (absolute_time_diff_us(get_absolute_time(), end) > 0) {
        tud_task();
        usbtmc_app_task_iter();
    }
}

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

static uint32_t dig_wave_snapshot[DMA_WORD_COUNT];
static volatile bool dig_wave_valid = false;

// function for SCPI file (matches scope_get_waveform), new digital wave
size_t scope_get_digital_waveform(void *dst, size_t max_bytes) {
    if (!dig_wave_valid || max_bytes < sizeof(dig_wave_snapshot)) return 0;
    memcpy(dst, dig_wave_snapshot, sizeof(dig_wave_snapshot));
    return sizeof(dig_wave_snapshot);
}

//add if analog or digital core 
void digital_main(){
    // tud_init() and stdio_uart_init() already called in main()
    scope_ctrl_init();

    init_print_timer();
    init_doorbell();
    rotenc_init();
    rotenc_init_irq();
    multicore_launch_core1(digital_main_core1);

    uart_config uart_type = {
        .baud = 1000000,
        .data_size = 8,
        .parity = UART_PARITY_NONE,
        .stop = 1
    };

    buf_stats stats[2];

    usb_sleep_ms(500); // keep USB alive during startup delay

    tftlcd_init_spi();
    tud_task();
    tftlcd_init();
    tud_task();
    ssd_init_pio_dma();
    tud_task();

    char msg[10];
        
    while (true) {
        tud_task(); //sample USB
        usbtmc_app_task_iter();

        if (pending_core0){
            pending_core0 = false;

            // 1. Copy BEFORE ringing Core 1's doorbell!
            uint finished_buf = core0_cur_buf ^ 1;
            memcpy(dig_wave_snapshot, buf[finished_buf].arr, sizeof(dig_wave_snapshot));
            dig_wave_valid = true;

            // 2. Now tell Core 1 it is safe to swap and overwrite finished_buf
            core0_cur_buf = finished_buf;
            multicore_doorbell_set_other_core(DOORBELL_NUM_CORE0_TO_CORE1);
        }

        if (print){
            print = false;
    
            //put things to print/display here
            // PRINT THIS
            update_buf_stats(&buf[core0_cur_buf], &stats[core0_cur_buf]);
            tud_task(); // keep USB serviced during math/printing
            printf("CH0 Period: %.4f us, Frequency: %.4f Hz, Duty Cycle: %.4f%%\n", 
                stats[core0_cur_buf].ch[0].period, 
                stats[core0_cur_buf].ch[0].freq, 
                stats[core0_cur_buf].ch[0].duty_cycle
            );

            int exp_true = log10(stats[core0_cur_buf].ch[0].freq);
            if (exp_true < 0) exp_true = 0;
            int exp_vis = 3 * (exp_true / 3);
            double mantissa = stats[core0_cur_buf].ch[0].freq / pow(10, exp_vis);
            snprintf(msg, sizeof(msg), "%4.*fE%dHZ", 3 - (exp_true % 3), mantissa, exp_vis);
            ssd_set_msg(msg);
        }
    }
    for(;;);
}

//===================================================
// ANALOG DEF, CORE 1 AND 0
//===================================================

// definitions + variables
//////////////////////////////////////////////////////////////////////////////
#define ADC_PIN         44 // GPIO 40-47
#define ADC_CHANNEL     (ADC_PIN - 40)
#define ANALOG_SAMPLES  4096 // power of 2; CMSIS RFFT size
#define SAMPLE_RATE_HZ  500000 // 500 kS/s max
#define ADC_CLK_HZ      48000000

#define SINGLE_FLAG     0x100u // tag in the FIFO word: this buffer was a one-shot
#define ANALOG_DEBUG_PRINT 1 // 1 = print measurements to UART twice a second

static int16_t analog_buf[2][ANALOG_SAMPLES];
static volatile uint32_t buf_time_us[2];
static volatile bool     buf_full[2]; // true = owned by core 0

static int16_t wave_snapshot[ANALOG_SAMPLES];
static bool    wave_valid;

static int dma_chan;

// Latest measurements
static struct { float freq_hz; float period_s; float avg_v; bool valid; } meas;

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
    adc_init();
    adc_gpio_init(ADC_PIN);
    adc_select_input(ADC_CHANNEL);
    adc_fifo_setup(true, true, 1, false, false);  //DREQ enabled
    adc_set_clkdiv(0);// 500 kS/s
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

    for (;;) {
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
        multicore_fifo_push_blocking((uint32_t)cur | (was_single ? SINGLE_FLAG : 0));
        cur ^= 1;

        if (was_single) mode = M_STOP;// state becomes DONE when core 0 has measured it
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
    // tud_init() and stdio_uart_init() already called in main()
    scope_ctrl_init(); // must happen before core 1 starts
    multicore_launch_core1(analog_main_core1);
#if ANALOG_DEBUG_PRINT
    absolute_time_t next_print = get_absolute_time();
#endif
    for (;;) {
        tud_task(); // USB must be serviced constantly
        usbtmc_app_task_iter(); // parse commands / start responses
        if (multicore_fifo_rvalid()) { // non-blocking: never park core 0
            process_buffer(multicore_fifo_pop_blocking());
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

int choose_mode(void){
    printf("Type 'd' or 'a' for analog or digital sampling (in 5 s): ");
    fflush(stdout);
    // Poll UART non-blockingly for 5 seconds while keeping USB alive
    int c = PICO_ERROR_TIMEOUT;
    absolute_time_t end = make_timeout_time_ms(5000);
    while (absolute_time_diff_us(get_absolute_time(), end) > 0) {
        tud_task();
        usbtmc_app_task_iter();
        if (c == PICO_ERROR_TIMEOUT) {
            c = getchar_timeout_us(0); // non-blocking check
            if (c != PICO_ERROR_TIMEOUT) {
                break; // got a character, no need to keep waiting
            }
        }
    }

    printf("\n\n");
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

int main(void)
{
    stdio_uart_init(); // NOT stdio_init_all(), bc of USB
    setbuf(stdout, NULL);
    tud_init(BOARD_TUD_RHPORT);
    int mode = 0;
    while (mode == 0) {
        mode = choose_mode();
    }

    if (mode == 1) {
        is_digital_mode = true;
        digital_main();
    }
    else if (mode == 2) {
        is_digital_mode = false;
        analog_main();
    }
    for (;;) tight_loop_contents();
}