//ONLY INCLUDE WHAT WE NEED
#include <stdio.h>
#include <stdbool.h>
#include "pico/stdlib.h"
#include "hardware/timer.h"
#include "hardware/irq.h"
//#include "hardware/adc.h" will need later for analog signals
//#include "hardware/dma.h"
#include "pico/multicore.h"
#include "parameters.h"
#include "shared_buf.h" //this is where the shared buffers are defined
#include "core1.h" // links core1.c to core0.c
#include "process_funcs.h"

/*
* CORE 0 FUNCTIONS 
* Read from a buffer -> claculate parameters  
* change flags 
* Mssg other core using doorbell
*/

//////////////////////////////////////////////////////////////////////////////
uint core0_cur_buf = 0; //buffer core 0 will read from 
bool pending = false; //can core0 change buffers
bool print = false; //should core 1 print
//////////////////////////////////////////////////////////////////////////////

// handle a doorbell by setting pending flag to true, when core 1 rings core0's doorbell sets penging flag on core0 to true 
// when core0 pending set to true, core1 finished writting to buffer
void doorbell_irq(){
    multicore_doorbell_clear_current_core(DOORBELL_NUM); //clear doorbell
    pending = true;
}

//initialize doorbell DOORBELL_NUM
void init_doorbell(){
    multicore_doorbell_clear_current_core(DOORBELL_NUM); //clear in case there were any left over doorbells
    irq_set_exclusive_handler(SIO_IRQ_BELL, doorbell_irq);
    irq_set_enabled(SIO_IRQ_BELL, true);
}

// sets print flag to true every 0.5 sec 
void print_iqr(){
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
    irq_set_exclusive_handler(TIMER0_IRQ_0, print_iqr);

    // enable TIMER0's IRQ 0
    irq_set_enabled(TIMER0_IRQ_0, true);

    // initialize TIMER0 to fire ALARM0 after 1 second
    hardware_alarm_set_target(0, timer_hw->timerawl + PRINT_TIME_US);
}

//initalize gpio sample pins as inputs
void init_gpio(){
    for (uint sample_pin_index = 0; sample_pin_index < NUM_SAMPLE_PINS; sample_pin_index++){
        gpio_init(sample_pin_index);
    }
}

void main(){
    stdio_init_all();
    init_gpio();
    init_print_timer();
    init_doorbell();
    multicore_launch_core1(main_core1);
    

    for(;;){
        double freq_hz = 0;

        //1. if pending core 0 switch buffer 
        if (pending){ //pending flag set from core 0 
            pending = false; 
            core0_cur_buf ^= 1u;
        }
        //2. if print (0.5s) calc and print 
        if(print){
            freq_hz = calc_digital_period(buf[core0_cur_buf]); // calcualte values
            printf("Frequency is %.3lf Hz.\n", freq_hz);
            //3. ring doorbell 
            multicore_doorbell_set_other_core(DOORBELL_NUM);
        }
    }
}