//ONLY INCLUDE WHAT WE NEED
#include <stdio.h>
#include <stdbool.h>
#include "pico/stdlib.h"
#include "hardware/timer.h"
#include "hardware/irq.h"
#include "hardware/adc.h"// will need later for analog signals
#include "hardware/dma.h"
#include "pico/multicore.h"
#include "parameters.h"
#include "shared_buf.h" //this is where the shared buffers are defined
//#include "process_funcs.h"
#include "peripherals.h"
#include "analog.h"
//#include "RP2350.h"
//#define ARM_MATH_CM0
//#include "arm_math.h"  // Include the ARM CMSIS-DSP library

// definitions + variables
//////////////////////////////////////////////////////////////////////////////
#define ADC_PIN 45
#define ADC_CHANNEL 5
#define ANALOG_SAMPLES 32768 //needs to be a power of 2 (2^15= 32768)
#define SAMPLE_RATE_HZ 100000
#define ADC_CLK_HZ 48000000 //max clk rate, used to set const clock rate 

static int16_t analog_buf[2][ANALOG_SAMPLES]; //2 buffers
static volatile uint32_t buf_time_us[2]; //array to keep track of time 

// core 1 - sampling 
//////////////////////////////////////////////////////////////////////////////

void init_adc_freerun() {
    // fill in
    adc_init(); //initialise the ADC HW

    adc_gpio_init(ADC_PIN); //Initialise the gpio for use as an ADC pin
    adc_select_input(ADC_CHANNEL); //Select an ADC input channel 5 

    adc_fifo_setup(true, true, 1, false, false); //Enable the ADC FIFO to store the generated samples.
    adc_set_clkdiv((float)ADC_CLK_HZ / SAMPLE_RATE_HZ - 1); //set constanst clock to use to find freq

    adc_fifo_drain(); //Drain the ADC FIFO, just in case 
    adc_run(true); //Enable or disable free-running sampling mode

    //implement DMA? 
}

void analog_main_core1() {
    init_adc_freerun();
    int cur = 0;

    for (;;){
        //sample + store to buffer 
        adc_fifo_drain(); //clears all samples in fifo
        uint32_t t0 = timer_hw->timerawl; //gets init start time

        for (int i = 0; i < ANALOG_SAMPLES; i++){
            analog_buf[cur][i] = adc_fifo_get_blocking() - 2048; //get new sample from fifo & remove DC offset (12-bit ADC with mid-scale at 2048)
        }
        buf_time_us[cur] = timer_hw->timerawl - t0; //get end time to fill one buffer
        multicore_fifo_push_blocking(cur ^ 1); //tell core 0 which buffer is ready to be read 
        cur ^= 1; //change buffer being written to 
    }
}

/*static float calc_freq_analog(int16_t *voltages) {
    // FREQ CALC- fourrier transform using arm_math library
    static float fft_input[ANALOG_SAMPLES];
    static float fft_output[ANALOG_SAMPLES];   
    static float magnitudes[ANALOG_SAMPLES/ 2]; // We only look at the positive half of the frequency spectrum ?

    //convert int16_t to float
    arm_q15_to_float(voltages, fft_input, ANALOG_SAMPLES);
    
    //init CMSIS FFT instance 
    arm_rfft_fast_instance_f32 fft_handler;
    arm_rfft_fast_init_f32(&fft_handler, ANALOG_SAMPLES);
    
    //execute transform 
    arm_rfft_fast_f32(&fft_handler, fft_input, fft_output, 0);

    //find magnutude/ freq 
    arm_cmplx_mag_f32(fft_output, magnitudes, ANALOG_SAMPLES / 2); //ignores neg voltages so only half 

    //find main freq 
    float max_value;
    uint32_t dominant_index;
    arm_max_f32(&magnitudes[1], (ANALOG_SAMPLES / 2) - 1, &max_value, &dominant_index);
    dominant_index += 1; //ignores idx 0, shifts idx back into correct place 

    float dominant_frequency = ((float)dominant_index * SAMPLE_RATE_HZ) / (float)ANALOG_SAMPLES;
    
    return (dominant_frequency);
}*/

// core 0 - calculations 
//////////////////////////////////////////////////////////////////////////////
int analog_main() {
    stdio_init_all();
    multicore_launch_core1(analog_main_core1);

    for (;;){
        //read from buffer 
        uint32_t idx = multicore_fifo_pop_blocking(); //waits for finished buffer
        //float freq = calc_freq_analog(analog_buf[idx]);
        //printf("freq: %.2f Hz\n", freq);
    }
}

