#define SAMPLE_TIME_US 10 // 12us is current limit; sample_pin_irq is too slow
#define CALCULATION_TIME_US 500000 //500000 us is .5 seconds

#define INPUT_TIME_US 12 

#define NUM_SAMPLE_PINS 1
//////////////////////////////////////////////////////////////////////////////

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

//////////////////////////////////////////////////////////////////////////////

// Constants/Config
const uint sample_pins[] = { 31 };

int calculate = 0; //flag for main to check when to calculate

volatile uint32_t double_buffer[2];
uint read_count = 0, write_count = 0;
bool read_dn = true, write_dn = false;
uint read_idx = 0, write_idx = 1;


//////////////////////////////////////////////////////////////////////////////

// Core 1

void sample_pin_irq();
void init_sample_timer();
void main_core1();

uint32_t pin27_reg = 0u;
uint32_t pin27_shift_count = 0u;

// samples the pin
void sample_pin_irq() {
    // acknowledge the interrupt for ALARM0 on TIMER0
    hw_set_bits(&timer0_hw->intr, 1u << 0);

    //double_buffer[write_idx] = (double_buffer[write_idx] << 1) | gpio_get(sample_pins[0]);
    //read_count++;

    // push the pin's value (0/1) to the intercore fifo
    uint32_t pin27_reg = (pin27_reg << 1) | gpio_get(sample_pins[0]);
    pin27_shift_count++;
    if (pin27_shift_count % (8 * sizeof(pin27_reg)) == 0)
        multicore_fifo_push_blocking(pin27_reg);

    // reinitialize TIMER0 to fire ALARM0 after SAMPLE_TIME_US us
    hardware_alarm_set_target(0, timer0_hw->timerawl + SAMPLE_TIME_US);
}

// initializes the timer to sample the pin at regular intervals
void init_sample_timer() {
    // enable ALARM0 in TIMER0
    hw_set_bits(&timer0_hw->inte, 1u << 0);

    // set up the sample_pin_irq handler
    irq_set_exclusive_handler(TIMER0_IRQ_0, sample_pin_irq);

    // enable TIMER0's IRQ 0
    irq_set_enabled(TIMER0_IRQ_0, true);

    // initialize TIMER0 to fire ALARM0 after 1 second
    hardware_alarm_set_target(0, timer0_hw->timerawl + 1000000);
}

// main routine for core1
void main_core1() {
    // initialize the timer to sample the pin at regular intervals
    init_sample_timer();

    // loop forever (avoids core1 exiting)
    while (true) {
        /*if (!write_dn && read_count >= 8 * sizeof(double_buffer[0])) {
            write_dn = true;
            multicore_fifo_push_blocking(write_idx);
        }
        
        if (write_dn && mulitcore_fifo_rvalid()) {
            write_idx = multicore_fifo_pop_blocking();
        }*/
    }
}

//////////////////////////////////////////////////////////////////////////////

// Core 0

void init_gpio();
int main();

void init_gpio(){
    // initialize gpio 27 as input
    for (uint sample_pin_index = 0; sample_pin_index < NUM_SAMPLE_PINS; sample_pin_index++){
        gpio_set_dir(sample_pins[sample_pin_index], GPIO_IN); 
        gpio_set_function(sample_pins[sample_pin_index], GPIO_FUNC_SIO);
        hw_clear_bits(&pads_bank0_hw->io[sample_pins[sample_pin_index]], PADS_BANK0_GPIO0_ISO_BITS);
        gpio_pull_down(sample_pins[sample_pin_index]);
    }
}

// flag for main to know to do calculations on the next cycle
void calculate_irq(){
    //acknowledge interrupt
    timer0_hw -> intr = (1u << TIMER_INTR_ALARM_1_LSB);
    
    //set calculation flag
    calculate = 1;

    // reinitialize TIMER1 to fire ALARM0 after CALCULATION_TIME_US us
    hardware_alarm_set_target(1, timer0_hw->timerawl + CALCULATION_TIME_US);
}

void init_calculation_timer(){
    // enable ALARM1 in TIMER0
    hw_set_bits(&timer0_hw->inte, 1u << TIMER_INTE_ALARM_1_LSB);

    // set up the sample_pin_irq handler
    irq_set_exclusive_handler(TIMER0_IRQ_1, calculate_irq);

    // enable TIMER0's IRQ 1
    irq_set_enabled(TIMER0_IRQ_1, true);

    // initialize TIMER0 to fire ALARM1 after .5 second
    hardware_alarm_set_target(1, timer0_hw->timerawl + CALCULATION_TIME_US);
}

//get frequency and period and print them
void calc_and_display(){
    uint32_t reg = multicore_fifo_pop_blocking();

    double period = calc_period(reg);
    double freq = calc_freq_from_period(period);

    printf("Frequency is: %lf Hz\n", freq);
    printf("Period is: %lf s\n", period);
}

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

int main() {
    stdio_init_all();
    init_gpio();
    init_input_gpio();
    init_calculation_timer();
    init_input_timer();
    multicore_launch_core1(main_core1);

    //infinite loop
    for(;;){
        if(calculate){
            calculate = 0;
            calc_and_display();
        }
    }

    return 0;
}