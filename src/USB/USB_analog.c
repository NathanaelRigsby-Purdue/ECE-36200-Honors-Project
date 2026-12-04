// analog_scope.c
// Analog acquisition (core 1, ADC + DMA) and measurements (core 0),
// restructured so USBTMC keeps being serviced and USB commands never touch
// the capture buffers directly.
//
// OWNERSHIP
//   core 1 : only writer of analog_buf[] (while buf_full[i] == false)
//            consumes commands from the scope_ctrl queue (RUN / STOP / SINGLE)
//   core 0 : USB (tud_task), SCPI parsing, FFT / measurements
//            only reader of analog_buf[] (while buf_full[i] == true)
//   Handoff: core 1 sets buf_full[i] and pushes i through the inter-core FIFO;
//            core 0 clears buf_full[i] when it is finished with the buffer.

#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include "pico/stdlib.h"
#include "pico/stdio_uart.h"
#include "hardware/timer.h"
#include "hardware/irq.h"
#include "hardware/adc.h"
#include "hardware/dma.h"
#include "hardware/sync.h"
#include "pico/multicore.h"
#include "parameters.h"
#include "shared_buf.h"
#include "process_funcs.h"
#include "peripherals.h"
#include "analog.h"
#include "arm_math.h"
#include "tusb.h"
#include "usbtmc_app.h"
#include "USB_queue_linker.h"

// definitions + variables
//////////////////////////////////////////////////////////////////////////////
#define ADC_PIN         44            // GPIO 40-47
#define ADC_CHANNEL     (ADC_PIN - 40)
#define ANALOG_SAMPLES  4096          // power of 2; CMSIS RFFT size
#define SAMPLE_RATE_HZ  500000        // 500 kS/s max
#define ADC_CLK_HZ      48000000

#define SINGLE_FLAG     0x100u        // tag in the FIFO word: this buffer was a one-shot
#define ANALOG_DEBUG_PRINT 0          // 1 = print measurements to UART twice a second

static int16_t analog_buf[2][ANALOG_SAMPLES];
static volatile uint32_t buf_time_us[2];
static volatile bool     buf_full[2];      // true = owned by core 0

// ADDED (waveform): copy of the most recent completed capture. Written and read
// on core 0 only, so a USB transfer can never see a half-updated buffer and
// never touches the buffer core 1 is filling.
static int16_t wave_snapshot[ANALOG_SAMPLES];
static bool    wave_valid;

static int dma_chan;

// Latest measurements. Written and read on core 0 only (the SCPI parser also
// runs on core 0), so no locking is needed.
static struct { float freq_hz; float period_s; float avg_v; bool valid; } meas;

bool scope_get_measurements(float *freq_hz, float *period_s, float *avg_v)
{
    if (!meas.valid) return false;
    *freq_hz  = meas.freq_hz;
    *period_s = meas.period_s;
    *avg_v    = meas.avg_v;
    return true;
}

// ADDED (waveform): accessors used by the SCPI parser (core 0)
// Copies the latest waveform (raw 12-bit ADC counts, int16) into dst.
// Returns the number of bytes copied, or 0 if no capture exists yet.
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
    adc_fifo_setup(true, true, 1, false, false);  // DREQ enabled
    adc_set_clkdiv(0);                            // full rate (500 kS/s)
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

    enum { M_STOP, M_RUN, M_SINGLE } mode = M_RUN;   // start free-running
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

        if (was_single) mode = M_STOP;    // state becomes DONE when core 0 has measured it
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

    if (!fft_ready) {                       // initialize the FFT instance once
        arm_rfft_fast_init_f32(&fft_handler, ANALOG_SAMPLES);
        fft_ready = true;
    }

    arm_q15_to_float(voltages, fft_input, ANALOG_SAMPLES);
    arm_rfft_fast_f32(&fft_handler, fft_input, fft_output, 0);
    arm_cmplx_mag_f32(fft_output, magnitudes, ANALOG_SAMPLES / 2);

    float max_value;
    uint32_t dominant_index;
    arm_max_f32(&magnitudes[1], (ANALOG_SAMPLES / 2) - 1, &max_value, &dominant_index);
    dominant_index += 1;                    // skipped bin 0 (DC)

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
    tud_task();                             // keep USB alive between the heavy steps
    float v = average_voltage(b);

    meas.freq_hz  = f;
    meas.period_s = (f > 0.0f) ? (1.0f / f) : 0.0f;
    meas.avg_v    = v;
    meas.valid    = true;

    memcpy(wave_snapshot, b, sizeof(wave_snapshot));   // ADDED (waveform)
    wave_valid = true;

    __dmb();
    buf_full[idx] = false;                  // give the buffer back to core 1
    if (was_single) scope_ctrl_set_state(ACQ_DONE);   // captured AND measured
}

// Entry point on core 0. Call this instead of the old analog_main().
// NOTE: call tusb_init() exactly once in the whole program; remove it here if
// main() already does it.
int main_analog_dot_c(void)
{
    stdio_uart_init();                      // NOT stdio_init_all(): USB belongs to TinyUSB
    scope_ctrl_init();                      // must happen before core 1 starts
    tud_init(BOARD_TUD_RHPORT);
    multicore_launch_core1(analog_main_core1);

#if ANALOG_DEBUG_PRINT
    absolute_time_t next_print = get_absolute_time();
#endif

    for (;;) {
        tud_task();                         // USB must be serviced constantly
        usbtmc_app_task_iter();             // parse commands / start responses

        if (multicore_fifo_rvalid()) {      // non-blocking: never park core 0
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
    return 0;
}

// // analog_scope.c
// // Analog acquisition (core 1, ADC + DMA) and measurements (core 0),
// // restructured so USBTMC keeps being serviced and USB commands never touch
// // the capture buffers directly.
// //
// // OWNERSHIP
// //   core 1 : only writer of analog_buf[] (while buf_full[i] == false)
// //            consumes commands from the scope_ctrl queue (RUN / STOP / SINGLE)
// //   core 0 : USB (tud_task), SCPI parsing, FFT / measurements
// //            only reader of analog_buf[] (while buf_full[i] == true)
// //   Handoff: core 1 sets buf_full[i] and pushes i through the inter-core FIFO;
// //            core 0 clears buf_full[i] when it is finished with the buffer.

// #include <stdio.h>
// #include <stdbool.h>
// #include <string.h>
// #include "pico/stdlib.h"
// #include "pico/stdio_uart.h"
// #include "hardware/timer.h"
// #include "hardware/irq.h"
// #include "hardware/adc.h"
// #include "hardware/dma.h"
// #include "hardware/sync.h"
// #include "pico/multicore.h"
// #include "parameters.h"
// #include "shared_buf.h"
// #include "process_funcs.h"
// #include "peripherals.h"
// #include "analog.h"
// #include "arm_math.h"
// #include "tusb.h"
// #include "usbtmc_app.h"
// #include "USB_queue_linker.h"

// // definitions + variables
// //////////////////////////////////////////////////////////////////////////////
// #define ADC_PIN         44            // GPIO 40-47
// #define ADC_CHANNEL     (ADC_PIN - 40)
// #define ANALOG_SAMPLES  4096          // power of 2; CMSIS RFFT size
// #define SAMPLE_RATE_HZ  500000        // 500 kS/s max
// #define ADC_CLK_HZ      48000000

// #define SINGLE_FLAG     0x100u        // tag in the FIFO word: this buffer was a one-shot
// #define ANALOG_DEBUG_PRINT 0          // 1 = print measurements to UART twice a second

// static int16_t analog_buf[2][ANALOG_SAMPLES];
// static volatile uint32_t buf_time_us[2];
// static volatile bool     buf_full[2];      // true = owned by core 0

// // ADDED (waveform): copy of the most recent completed capture. Written and read
// // on core 0 only, so a USB transfer can never see a half-updated buffer and
// // never touches the buffer core 1 is filling.
// static int16_t wave_snapshot[ANALOG_SAMPLES];
// static bool    wave_valid;

// static int dma_chan;

// // Latest measurements. Written and read on core 0 only (the SCPI parser also
// // runs on core 0), so no locking is needed.
// static struct { float freq_hz; float period_s; float avg_v; bool valid; } meas;

// bool scope_get_measurements(float *freq_hz, float *period_s, float *avg_v)
// {
//     if (!meas.valid) return false;
//     *freq_hz  = meas.freq_hz;
//     *period_s = meas.period_s;
//     *avg_v    = meas.avg_v;
//     return true;
// }

// // ADDED (waveform): accessors used by the SCPI parser (core 0)
// // Copies the latest waveform (raw 12-bit ADC counts, int16) into dst.
// // Returns the number of bytes copied, or 0 if no capture exists yet.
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
//     adc_fifo_setup(true, true, 1, false, false);  // DREQ enabled
//     adc_set_clkdiv(0);                            // full rate (500 kS/s)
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

//     enum { M_STOP, M_RUN, M_SINGLE } mode = M_RUN;   // start free-running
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

//         if (was_single) mode = M_STOP;    // state becomes DONE when core 0 has measured it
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

//     if (!fft_ready) {                       // initialize the FFT instance once
//         arm_rfft_fast_init_f32(&fft_handler, ANALOG_SAMPLES);
//         fft_ready = true;
//     }

//     arm_q15_to_float(voltages, fft_input, ANALOG_SAMPLES);
//     arm_rfft_fast_f32(&fft_handler, fft_input, fft_output, 0);
//     arm_cmplx_mag_f32(fft_output, magnitudes, ANALOG_SAMPLES / 2);

//     float max_value;
//     uint32_t dominant_index;
//     arm_max_f32(&magnitudes[1], (ANALOG_SAMPLES / 2) - 1, &max_value, &dominant_index);
//     dominant_index += 1;                    // skipped bin 0 (DC)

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
//     tud_task();                             // keep USB alive between the heavy steps
//     float v = average_voltage(b);

//     meas.freq_hz  = f;
//     meas.period_s = (f > 0.0f) ? (1.0f / f) : 0.0f;
//     meas.avg_v    = v;
//     meas.valid    = true;

//     memcpy(wave_snapshot, b, sizeof(wave_snapshot));   // ADDED (waveform)
//     wave_valid = true;

//     __dmb();
//     buf_full[idx] = false;                  // give the buffer back to core 1
//     if (was_single) scope_ctrl_set_state(ACQ_DONE);   // captured AND measured
// }

// // Entry point on core 0. Call this instead of the old analog_main().
// // NOTE: call tusb_init() exactly once in the whole program; remove it here if
// // main() already does it.
// int main(void)
// {
//     stdio_uart_init();                      // NOT stdio_init_all(): USB belongs to TinyUSB
//     scope_ctrl_init();                      // must happen before core 1 starts
//     tud_init(BOARD_TUD_RHPORT);
//     multicore_launch_core1(analog_main_core1);

// #if ANALOG_DEBUG_PRINT
//     absolute_time_t next_print = get_absolute_time();
// #endif

//     for (;;) {
//         tud_task();                         // USB must be serviced constantly
//         usbtmc_app_task_iter();             // parse commands / start responses

//         if (multicore_fifo_rvalid()) {      // non-blocking: never park core 0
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
//     return 0;
// }

// // // analog_scope.c
// // // Analog acquisition (core 1, ADC + DMA) and measurements (core 0),
// // // restructured so USBTMC keeps being serviced and USB commands never touch
// // // the capture buffers directly.
// // //
// // // OWNERSHIP
// // //   core 1 : only writer of analog_buf[] (while buf_full[i] == false)
// // //            consumes commands from the scope_ctrl queue (RUN / STOP / SINGLE)
// // //   core 0 : USB (tud_task), SCPI parsing, FFT / measurements
// // //            only reader of analog_buf[] (while buf_full[i] == true)
// // //   Handoff: core 1 sets buf_full[i] and pushes i through the inter-core FIFO;
// // //            core 0 clears buf_full[i] when it is finished with the buffer.

// // #include <stdio.h>
// // #include <stdbool.h>
// // #include <string.h>
// // #include "pico/stdlib.h"
// // #include "pico/stdio_uart.h"
// // #include "hardware/timer.h"
// // #include "hardware/irq.h"
// // #include "hardware/adc.h"
// // #include "hardware/dma.h"
// // #include "hardware/sync.h"
// // #include "pico/multicore.h"
// // #include "parameters.h"
// // #include "shared_buf.h"
// // #include "process_funcs.h"
// // #include "peripherals.h"
// // #include "analog.h"
// // #include "arm_math.h"
// // #include "tusb_config.h"
// // #include "tusb.h"
// // #include "USB_include/usbtmc_app.h"
// // #include "USB_include/USB_queue_linker.h"

// // // definitions + variables
// // //////////////////////////////////////////////////////////////////////////////
// // #define ADC_PIN         44            // GPIO 40-47
// // #define ADC_CHANNEL     (ADC_PIN - 40)
// // #define ANALOG_SAMPLES  4096          // power of 2; CMSIS RFFT size
// // #define SAMPLE_RATE_HZ  500000        // 500 kS/s max
// // #define ADC_CLK_HZ      48000000

// // #define SINGLE_FLAG     0x100u        // tag in the FIFO word: this buffer was a one-shot
// // #define ANALOG_DEBUG_PRINT 0          // 1 = print measurements to UART twice a second

// // static int16_t analog_buf[2][ANALOG_SAMPLES];
// // static volatile uint32_t buf_time_us[2];
// // static volatile bool     buf_full[2];      // true = owned by core 0

// // static int dma_chan;

// // // Latest measurements. Written and read on core 0 only (the SCPI parser also
// // // runs on core 0), so no locking is needed.
// // static struct { float freq_hz; float period_s; float avg_v; bool valid; } meas;

// // bool scope_get_measurements(float *freq_hz, float *period_s, float *avg_v)
// // {
// //     if (!meas.valid) return false;
// //     *freq_hz  = meas.freq_hz;
// //     *period_s = meas.period_s;
// //     *avg_v    = meas.avg_v;
// //     return true;
// // }

// // // core 1 - sampling
// // //////////////////////////////////////////////////////////////////////////////
// // static void init_adc_freerun(void)
// // {
// //     adc_init();
// //     adc_gpio_init(ADC_PIN);
// //     adc_select_input(ADC_CHANNEL);
// //     adc_fifo_setup(true, true, 1, false, false);  // DREQ enabled
// //     adc_set_clkdiv(0);                            // full rate (500 kS/s)
// //     dma_chan = dma_claim_unused_channel(true);
// // }

// // void analog_main_core1(void)
// // {
// //     init_adc_freerun();

// //     dma_channel_config cfg = dma_channel_get_default_config(dma_chan);
// //     channel_config_set_transfer_data_size(&cfg, DMA_SIZE_16);
// //     channel_config_set_read_increment(&cfg, false);
// //     channel_config_set_write_increment(&cfg, true);
// //     channel_config_set_dreq(&cfg, DREQ_ADC);

// //     enum { M_STOP, M_RUN, M_SINGLE } mode = M_RUN;   // start free-running
// //     scope_ctrl_set_state(ACQ_RUNNING);
// //     int cur = 0;

// //     for (;;) {
// //         // 1. Commands from core 0, handled only between captures
// //         scope_cmd_t c;
// //         while (scope_ctrl_poll(&c)) {
// //             switch (c) {
// //             case CMD_RUN:    mode = M_RUN;    scope_ctrl_set_state(ACQ_RUNNING); break;
// //             case CMD_STOP:   mode = M_STOP;   scope_ctrl_set_state(ACQ_STOPPED); break;
// //             case CMD_SINGLE: mode = M_SINGLE; scope_ctrl_set_state(ACQ_ARMED);   break;
// //             }
// //         }

// //         // 2. Idle if stopped, or if core 0 still owns the buffer we want to fill
// //         if (mode == M_STOP || buf_full[cur]) {
// //             sleep_us(100);
// //             continue;
// //         }

// //         // 3. Capture one buffer (a STOP received now takes effect after this)
// //         adc_run(false);
// //         adc_fifo_drain();
// //         dma_channel_configure(dma_chan, &cfg, analog_buf[cur], &adc_hw->fifo,
// //                               ANALOG_SAMPLES, true);
// //         uint32_t t0 = timer_hw->timerawl;
// //         adc_run(true);
// //         dma_channel_wait_for_finish_blocking(dma_chan);
// //         buf_time_us[cur] = timer_hw->timerawl - t0;
// //         adc_run(false);

// //         // 4. Hand the finished buffer to core 0
// //         bool was_single = (mode == M_SINGLE);
// //         __dmb();
// //         buf_full[cur] = true;
// //         multicore_fifo_push_blocking((uint32_t)cur | (was_single ? SINGLE_FLAG : 0));
// //         cur ^= 1;

// //         if (was_single) mode = M_STOP;    // state becomes DONE when core 0 has measured it
// //     }
// // }

// // // core 0 - calculations
// // //////////////////////////////////////////////////////////////////////////////
// // static float calc_freq_analog(int16_t *voltages)
// // {
// //     static float fft_input[ANALOG_SAMPLES];
// //     static float fft_output[ANALOG_SAMPLES];
// //     static float magnitudes[ANALOG_SAMPLES / 2];
// //     static arm_rfft_fast_instance_f32 fft_handler;
// //     static bool fft_ready = false;

// //     if (!fft_ready) {                       // initialize the FFT instance once
// //         arm_rfft_fast_init_f32(&fft_handler, ANALOG_SAMPLES);
// //         fft_ready = true;
// //     }

// //     arm_q15_to_float(voltages, fft_input, ANALOG_SAMPLES);
// //     arm_rfft_fast_f32(&fft_handler, fft_input, fft_output, 0);
// //     arm_cmplx_mag_f32(fft_output, magnitudes, ANALOG_SAMPLES / 2);

// //     float max_value;
// //     uint32_t dominant_index;
// //     arm_max_f32(&magnitudes[1], (ANALOG_SAMPLES / 2) - 1, &max_value, &dominant_index);
// //     dominant_index += 1;                    // skipped bin 0 (DC)

// //     return ((float)dominant_index * SAMPLE_RATE_HZ) / (float)ANALOG_SAMPLES;
// // }

// // static float average_voltage(int16_t *voltages)
// // {
// //     float temp = 0;
// //     for (int i = 0; i < ANALOG_SAMPLES; i++) {
// //         temp += voltages[i] / (float)(1 << 12) * 3.3f;
// //     }
// //     return temp / ANALOG_SAMPLES;
// // }

// // static void process_buffer(uint32_t msg)
// // {
// //     uint32_t idx = msg & 0xFFu;
// //     bool was_single = (msg & SINGLE_FLAG) != 0;
// //     int16_t *b = analog_buf[idx];

// //     float f = calc_freq_analog(b);
// //     tud_task();                             // keep USB alive between the heavy steps
// //     float v = average_voltage(b);

// //     meas.freq_hz  = f;
// //     meas.period_s = (f > 0.0f) ? (1.0f / f) : 0.0f;
// //     meas.avg_v    = v;
// //     meas.valid    = true;

// //     __dmb();
// //     buf_full[idx] = false;                  // give the buffer back to core 1
// //     if (was_single) scope_ctrl_set_state(ACQ_DONE);   // captured AND measured
// // }

// // // Entry point on core 0. Call this instead of the old analog_main().
// // // NOTE: call tusb_init() exactly once in the whole program; remove it here if
// // // main() already does it.
// // int main(void)
// // {
// //     stdio_uart_init();                      // NOT stdio_init_all(): USB belongs to TinyUSB
// //     scope_ctrl_init();                      // must happen before core 1 starts
// //     tud_init(BOARD_TUD_RHPORT);
// //     multicore_launch_core1(analog_main_core1);

// // #if ANALOG_DEBUG_PRINT
// //     absolute_time_t next_print = get_absolute_time();
// // #endif

// //     for (;;) {
// //         tud_task();                         // USB must be serviced constantly
// //         usbtmc_app_task_iter();             // parse commands / start responses

// //         if (multicore_fifo_rvalid()) {      // non-blocking: never park core 0
// //             process_buffer(multicore_fifo_pop_blocking());
// //         }

// // #if ANALOG_DEBUG_PRINT
// //         if (absolute_time_diff_us(get_absolute_time(), next_print) <= 0) {
// //             next_print = make_timeout_time_ms(500);
// //             printf("Freq %.2f Hz  Period %.6f s  Avg %.3f V\n",
// //                    meas.freq_hz, meas.period_s, meas.avg_v);
// //         }
// // #endif
// //     }
// //     return 0;
// // }