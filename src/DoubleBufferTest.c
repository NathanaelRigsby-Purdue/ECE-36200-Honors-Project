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
#include "process_funcs.h"
#include "parameters.h"

//////////////////////////////////////////////////////////////////////////////

//SHARED VAR BETWEEN CORES
static volatile uint32_t buf[2][BUF_LEN]; //2 buffers, each 10,000*8 bits in len/ can store 10kB samples 
static volatile uint32_t buf_in_use[2]; //keeps track of if buffer is in use { buf0_in_use, buf1_in_use } 0 = not in use, 1 = in use
static volatile uint32_t buf_time[2]; //time each buffer is filled in, USED INSDEAD OF 10US SAMPLING { buf0_fill_period, buf1_fill_period } in us
static volatile bool calculate = false;

//////////////////////////////////////////////////////////////////////////////
// FUNCTION DECLARATIONS 
// core 1  
void main_core1();

// core 0 
void init_gpio();
int main();
void change_input();
void init_input_timer();
void init_input_gpio();

//////////////////////////////////////////////////////////////////////////////
// CORE 1 FUNCTION DEFS 

int core1_cur_buf = 0;
bool write_done = false;

/*void sample_irq () {
    static int idx = 0;

    // acknowledge the interrupt for ALARM1 on TIMER0
    hw_set_bits(&timer_hw->intr, 1u << TIMER_INTR_ALARM_1_LSB);
    
    buf[core1_cur_buf][idx / 32] |= ((sio_hw->gpio_hi_in >> (sample_pins[0] - 32)) & 1u) << (idx % 32); //store sample in buffer
    idx++;
    write_done = (idx >= BUF_LEN * 32); //check if buffer is full -> trigger doorbell 

    // reinitialize TIMER0 to fire ALARM1 after SAMPLE_TIME_US
    hardware_alarm_set_target(1, timer_hw->timerawl + SAMPLE_TIME_US);
}

void init_sample_timer() {
    // initializes the timer to sample the pin at regular intervals
    // enable ALARM1 in TIMER0
    hw_set_bits(&timer0_hw->inte, 1u << TIMER_INTE_ALARM_1_LSB);

    // set up the sample_pin_irq handler
    irq_set_exclusive_handler(TIMER0_IRQ_1, sample_irq);

    // enable TIMER0's IRQ 1
    irq_set_enabled(TIMER0_IRQ_1, true);

    // initialize TIMER0 to fire ALARM1 after SAMPLE_TIME_US
    hardware_alarm_set_target(1, timer_hw->timerawl + SAMPLE_TIME_US);
}*/

// main routine for core1
void main_core1() {
    // loop forever (avoids core1 exiting), ALWAYSsampling 

    /*init_sample_timer();

    while (true) {
        if (write_done) {
            write_done = false;
            irq_set_enabled(TIMER0_IRQ_1, false); //disable irq to stop sampling
            buf_in_use[core1_cur_buf] = 0; //set buffer to not in use

            multicore_fifo_push_blocking(core1_cur_buf); //tell core 0 which buffer is full 

            core1_cur_buf ^= 1; //switch to the other buffer

            init_sample_timer(); //reenable irq to start sampling again
        }


    }*/

    //old while loop for sampling 
    while (true) {
    //1. check if buffer n in use, init check buf[0] 
        while(buf_in_use[core1_cur_buf]); // only gets past loop once buf is not in use
        
        buf_in_use[core1_cur_buf] = 1; //set to in use

        uint32_t time_start = timer_hw->timerawl; //get sample start time

    //2. save pin sample to buf
        for (int i = 0; i < BUF_LEN; i++){
            uint32_t temp = 0; //temp var to store val into buf, needed to set all bits back to 0 or |= will not work
            for (int y = 0; y<32; y++){ //saves 32 bits of data 
                temp |= ((sio_hw->gpio_hi_in >> (sample_pins[0] - 32)) & 1u) << y; 
                sleep_us(10);
            }
            buf[core1_cur_buf][i] = temp;
        }

    //3. save sample end-start time to find len of buffer (sample rate = buf_samples/ buf_time)
        buf_time[core1_cur_buf] = timer_hw->timerawl - time_start;

    //4. set buf to not in use, send through FIFO buf[n] full, restart loop set n to next buffer 
        multicore_fifo_push_blocking(core1_cur_buf); //tell core 0 which buffer is full
        buf_in_use[core1_cur_buf] = 0; //set buffer to not in use
        core1_cur_buf ^= 1;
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
    calculate = true; 

    // reinitialize TIMER0 to fire ALARM0 after PRINT_TIME_US us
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
    init_print_timer();
    init_input_gpio();
    init_input_timer();
    multicore_launch_core1(main_core1);

    setbuf(stdout, NULL);
    uint32_t read_buf = 0;

    while(true){
    //1. wait for fifo signal from core 1 to start processing data 

        //read_buf = multicore_fifo_pop_blocking(); //<- if buf 0 or 1 was written to
        read_buf = 0;
        //printf("read buff %x\n", read_buf);

    //2. only calculates and prints values every 0.5 seconds 
        if (!calculate) continue;
        calculate = false;
        //buf_in_use[read_buf] = 1;

    //3. calculate freq etc, set buffer to not in use 
        //freq calc here 
        double sample_period_s = 0;
        double freq_hz = 0;

        sample_period_s = buf_time[read_buf] * 1e-6 / BUF_LEN; 

        freq_hz = calc_digital_period2(buf[read_buf], sample_period_s);

    //4. set buffer to not in use
        //buf_in_use[read_buf] = 0;

    //5. print statement 
        printf("\rFrequency: %.3f\n", freq_hz);
        sleep_ms(1000);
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