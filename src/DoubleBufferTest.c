//notes core 1 samples, core 0 processes 

#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include "pico/stdlib.h"
//#include "hardware/timer.h"
//#include "hardware/irq.h"
//#include "hardware/adc.h"
//#include "hardware/dma.h"
////#include "hardware/xosc.h"
#include "pico/multicore.h"
////#include "hardware/regs/clocks.h"
////#include "hardware/clocks.h"
//#include "pico/runtime_init.h"
////#include "hardware/pwm.h"
//#include "queue.h"
////#include "hardware/spi.h"

//////////////////////////////////////////////////////////////////////////////
// PIN DEF
#define NUM_SAMPLE_PINS 1
const uint sample_pins[] = {28};
#define FREQ_PIN 32 

// CONSTANTS 
//#define SAMPLE_TIME_US 10 //DO NOT WANT TO USE, LIMITS FREQ WE CAN MEASURE  
#define BUF_SAMPLES 80000 //10kB*  8 bits
#define BUF_LEN (BUF_SAMPLES / 32) //80000 bits / 32 uint32 
#define PRINT_TIME_US 500000 //prints every 0.5s
#define TEST_FREQ_HZ 100000
#define INPUT_TIME_US (1/TEST_FREQ_HZ)

//SHARED VAR BETWEEN CORES
static uint32_t buf[2][BUF_LEN]; //2 buffers, each 10,000*8 bits in len/ can store 10kB samples 
static uint32_t buf_in_use[2]; // keeps track of if buffer is in use
static uint32_t buf_time[2]; //time each buffer is filled in, USED INSDEAD OF 10US SAMPLING
static volatile bool calculate = false;

//////////////////////////////////////////////////////////////////////////////
// FUNCTION DECLARATIONS 
// core 1  
void main_core1();
//
// core 0 
void init_gpio();
int main();
void int_print_iqr();
void change_input();
void init_input_timer();
void init_input_gpio();

//////////////////////////////////////////////////////////////////////////////
// CORE 1 FUNCTION DEFS 
// main routine for core1
void main_core1() {
    // loop forever (avoids core1 exiting), ALWAYS sampling 
    int cur_buf =0; //sets current buffer to 0 

    while (true) {
    //1. check if buffer n in use, init check buf[0] 
        if (buf_in_use[cur_buf] == 0){ //not in use
            continue; // only contunies if true 
        }
        buf_in_use[cur_buf] = 1; //set to in use

        uint32_t time_start = timer_hw->timerawl; //get sample start time

    //2. save pin sample to buf
        for (uint32_t i=0; i<BUF_LEN; i++){
            uint32_t temp= 0; //temp var to store val into buf, needed to set all bits back to 0 or |= will not work
            for (int y=0; y<32;y++){
                temp |= ((sio_hw->gpio_in >> sample_pins[0]) & 1u) << y;
            }
            buf[cur_buf][i]= temp;
        }

    //3. save sample end-start time to find len of buffer (sample rate = buf_samples/ buf_time)
        buf_time[cur_buf] = timer_hw->timerawl - time_start;

    //4. set buf to not in use, send through FIFO buf[n] full, restart loop set n to next buffer 
        multicore_fifo_push_blocking(cur_buf+1); //tell core 0 which buffer is full (1 OR 2 NOT 0 OR 1)
        cur_buf ^=1; 
    }
}

//////////////////////////////////////////////////////////////////////////////
// CORE 0 FUNCTION DEFS
void init_gpio(){
    // initialize gpio piins as INPUTS 
    for (uint sample_pin_index = 0; sample_pin_index < NUM_SAMPLE_PINS; sample_pin_index++){
        gpio_set_dir(sample_pins[sample_pin_index], GPIO_IN); 
        gpio_set_function(sample_pins[sample_pin_index], GPIO_FUNC_SIO);
        hw_clear_bits(&pads_bank0_hw->io[sample_pins[sample_pin_index]], PADS_BANK0_GPIO0_ISO_BITS);
        gpio_pull_down(sample_pins[sample_pin_index]);
    }
}

void print_iqr(){
    // acknowledge the interrupt for ALARM0 on TIMER0
    hw_set_bits(&timer_hw->intr, 1u << 0);

    //set print var to true 
    calculate= true; 

    // reinitialize TIMER0 to fire ALARM0 after 0.5s
    hardware_alarm_set_target(0, timer_hw->timerawl + PRINT_TIME_US);
}

void init_print_timer() {
    // initializes the timer to sample the pin at regular intervals use for print statement
    // enable ALARM0 in TIMER0
    hw_set_bits(&timer0_hw->inte, 1u << 0);

    // set up the sample_pin_irq handler
    irq_set_exclusive_handler(TIMER0_IRQ_0, print_iqr);

    // enable TIMER0's IRQ 0
    irq_set_enabled(TIMER0_IRQ_0, true);

    // initialize TIMER0 to fire ALARM0 after 1 second
    hardware_alarm_set_target(0, timer_hw->timerawl + PRINT_TIME_US);
}

int main(){
    //calculations 
    stdio_init_all();
    init_gpio();
    multicore_launch_core1(main_core1);

    while(true){
    //1. wait for fifo signal from core 1 to start processing data 
        uint32_t read_buf = multicore_fifo_pop_blocking()-1; //<- if buf 1 or 2 was written to (Converted to 0 or 1)

    //2. calculate freq etc, set buffer to not in use 
        //freq calc here 

        //set buffer to not in use
        buf_in_use[read_buf] = 0;

    //3. print statement 
        if (calculate){
            calculate= false;
            //print statement here 
        }
    }

}

//////////////////////////////////////////////////////////////////////////////
// test wave functions 
void change_input(){
    timer0_hw -> intr = (1u << TIMER_INTR_ALARM_2_LSB);
    sio_hw -> gpio_hi_togl = (1u << 0);
    hardware_alarm_set_target(2, timer0_hw->timerawl + INPUT_TIME_US);
}

void init_input_timer(){
    // enable ALARM2 in TIMER0
    hw_set_bits(&timer0_hw->inte, 1u << TIMER_INTE_ALARM_2_LSB);

    // set up the sample_pin_irq handler
    irq_set_exclusive_handler(TIMER0_IRQ_2, change_input);

    // enable TIMER0's IRQ 1
    irq_set_enabled(TIMER0_IRQ_2, true);

    // initialize TIMER0 to fire ALARM2 after input time
    hardware_alarm_set_target(2, timer0_hw->timerawl + INPUT_TIME_US);
}

void init_input_gpio(){
    gpio_init(32);
    gpio_set_dir(32, GPIO_OUT);
}