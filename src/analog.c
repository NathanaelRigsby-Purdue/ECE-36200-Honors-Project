// //ONLY INCLUDE WHAT WE NEED
// #pragma once
// #include <stdio.h>
// #include <stdbool.h>
// #include "pico/stdlib.h"
// #include "hardware/timer.h"
// #include "hardware/irq.h"
// #include "hardware/adc.h"// will need later for analog signals
// #include "hardware/dma.h"
// #include "pico/multicore.h"
// #include "parameters.h"
// #include "shared_buf.h" //this is where the shared buffers are defined
// #include "process_funcs.h"
// #include "peripherals.h"
// #include "analog.h"
// #include "arm_math.h"  // Include the ARM CMSIS-DSP library

<<<<<<< Updated upstream
// definitions + variables
//////////////////////////////////////////////////////////////////////////////
#define ADC_PIN 44 //GPIO 40–47
#define ADC_CHANNEL (ADC_PIN - 40)
#define ANALOG_SAMPLES 4096 //needs to be a power of 2 FFT library only supports 4096 samples, 
// ^ possibly change to diff function if we don't want to change sample rate
#define SAMPLE_RATE_HZ 500000 // 500 kS/s max 
#define ADC_CLK_HZ 48000000 // 
//max clk rate, used to set const clock rate, 48M hz
#define TRIGGER_LEVEL 1
=======
// // definitions + variables
// //////////////////////////////////////////////////////////////////////////////
// #define ADC_PIN 44 //GPIO 40–47
// #define ADC_CHANNEL (ADC_PIN - 40)
// #define ANALOG_SAMPLES 4096 //needs to be a power of 2 FFT library only supports 4096 samples, 
// // ^ possibly change to diff function if we don't want to change sample rate
// #define SAMPLE_RATE_HZ 500000 // 500 kS/s max 
// #define ADC_CLK_HZ 48000000 // 
// //max clk rate, used to set const clock rate, 48M hz
// #define TRIGGER_LEVEL 1.0
>>>>>>> Stashed changes

// static int16_t analog_buf[2][ANALOG_SAMPLES]; //2 buffers
// static volatile uint32_t buf_time_us[2]; //array to keep track of time 

// static int dma_chan;

// void init_adc_freerun() {
//     adc_init();
//     adc_gpio_init(ADC_PIN);
//     adc_select_input(ADC_CHANNEL);
//     adc_fifo_setup(true, true, 1, false, false);  // DREQ enabled
//     adc_set_clkdiv(0);//(float)ADC_CLK_HZ / SAMPLE_RATE_HZ - 1);
//     dma_chan = dma_claim_unused_channel(true);
// }

// void analog_main_core1() {
//     init_adc_freerun();
//     int cur = 0;

//     //dma 
//     dma_channel_config cfg = dma_channel_get_default_config(dma_chan);
//     channel_config_set_transfer_data_size(&cfg, DMA_SIZE_16);
//     channel_config_set_read_increment(&cfg, false);
//     channel_config_set_write_increment(&cfg, true);
//     channel_config_set_dreq(&cfg, DREQ_ADC);

<<<<<<< Updated upstream
    for (;;) {
        adc_run(false);
        adc_fifo_drain();
        //keep sampling until value > trigger level 
        // sample using adc, once threshold met then use dma to fill buffer
       
        adc_run(true); //let adc freerun 
        while (adc_hw->result < TRIGGER_LEVEL){
            continue; //continues looping until adc samples value > trigger
        }

        adc_run(false);
        //config dma
        dma_channel_configure(dma_chan, &cfg, analog_buf[cur], &adc_hw->fifo,
                              ANALOG_SAMPLES, true);
        uint32_t t0 = timer_hw->timerawl;

        adc_run(true);
        
        dma_channel_wait_for_finish_blocking(dma_chan);
        buf_time_us[cur] = timer_hw->timerawl - t0;
        adc_run(false);
=======
//     for (;;) {
//         adc_run(false);
//         adc_fifo_drain();
//         //keep sampling until value > trigger level 
//         // sample using adc, once threshold met then use dma to fill buffer
       
//         adc_run(true); //let adc freerun 
//         while (adc_hw->result < TRIGGER_LEVEL ){
//             continue; //continues looping until adc samples value > trigger
//         }
>>>>>>> Stashed changes

//         adc_run(false);
//         //config dma
//         dma_channel_configure(dma_chan, &cfg, analog_buf[cur], &adc_hw->fifo,
//                               ANALOG_SAMPLES, true);
//         uint32_t t0 = timer_hw->timerawl;

//         adc_run(true);
        
//         dma_channel_wait_for_finish_blocking(dma_chan);
//         buf_time_us[cur] = timer_hw->timerawl - t0;
//         adc_run(false);

//         for (int i = 0; i < ANALOG_SAMPLES; i++) analog_buf[cur][i] -= 0;  // remove DC offset

//         multicore_fifo_push_blocking(cur);
//         cur ^= 1;
//     }
// }

// static float calc_freq_analog(int16_t *voltages) {
//     // FREQ CALC- fourrier transform using arm_math library
//     static float fft_input[ANALOG_SAMPLES];
//     static float fft_output[ANALOG_SAMPLES];   
//     static float magnitudes[ANALOG_SAMPLES/ 2]; // We only look at the positive half of the frequency spectrum ?

//     //convert int16_t to float32_t
//     arm_q15_to_float(voltages, fft_input, ANALOG_SAMPLES);
    
//     //init CMSIS FFT instance 
//     arm_rfft_fast_instance_f32 fft_handler;
//     arm_rfft_fast_init_f32(&fft_handler, ANALOG_SAMPLES);
    
//     //execute transform 
//     arm_rfft_fast_f32(&fft_handler, fft_input, fft_output, 0);

//     //find magnutude/ freq 
//     arm_cmplx_mag_f32(fft_output, magnitudes, ANALOG_SAMPLES / 2); //ignores neg voltages so only half 

//     //find main freq 
//     float max_value;
//     uint32_t dominant_index;
//     arm_max_f32(&magnitudes[1], (ANALOG_SAMPLES / 2) - 1, &max_value, &dominant_index);
//     dominant_index += 1; //ignores idx 0, shifts idx back into correct place 

//     float dominant_frequency = ((float)dominant_index * SAMPLE_RATE_HZ) / (float)ANALOG_SAMPLES;
    
//     return (dominant_frequency);
// }

// static float average_voltage(int16_t *voltages){
//     float temp= 0;
//     for( int i =0; i < ANALOG_SAMPLES; i++){
//         temp += voltages[i]/(float)(1<<12) * 3.3;
//     }
//     return (temp/ANALOG_SAMPLES);
// }

// // core 0 - calculations 
// //////////////////////////////////////////////////////////////////////////////
// int main() {
//     stdio_init_all();
//     sleep_ms(2000);
//     multicore_launch_core1(analog_main_core1);
//     printf("Hello World\n");

//     for (;;){
//         //read from buffer 
//         uint32_t idx = multicore_fifo_pop_blocking(); //waits for finished buffer
//         float freq = calc_freq_analog(analog_buf[idx]);
//         float avg_v = average_voltage(analog_buf[idx]);
//         float period = 1/freq;
//         printf("Trigger level: %.2f V\n", TRIGGER_LEVEL);
//         printf("First buffer value: %.2f V\n", analog_buf[idx][0]);
//         printf("Second buffer value: %.2f V\n", analog_buf[idx][1]);
//         printf("Third buffer value: %.2f V\n", analog_buf[idx][3]);
//         printf("Freq:       %.2f Hz\n", freq);
//         printf("Period:       %.4f S\n", period);
//         printf("Avg Voltage:     %.2f V\n", avg_v);
//         printf("033[3A\r");
//     }
// }

