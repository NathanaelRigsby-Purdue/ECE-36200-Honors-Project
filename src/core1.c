//ONLY INCLUDE WHAT WE NEED
#include <stdio.h>
#include <stdbool.h>
#include "pico/stdlib.h"
#include "hardware/timer.h"
#include "hardware/irq.h"
#include "hardware/pio.h"
//#include "hardware/adc.h" will need later for analog signals
//#include "hardware/dma.h"
#include "pico/multicore.h"
#include "parameters.h"
#include "shared_buf.h" //this is where the shared buffers are defined
#include "core1.h"
#include "sample.pio.h"

/*
* CORE 1 FUNCTIONS
* Write to a buffer
* Change flags
* Message other core using doorbells
*/

uint core1_cur_buf = 0; //current buffer core 1 will write to
// bool pending_core1 = true; //can core1 change buffers?
// bool core1_cur_buf_full = false; //is core1's buffer full?
// bool doorbell_rang = false; //only ring the doorbell once
volatile bool pending_core1 = true;       
volatile bool core1_cur_buf_full = false; 
static bool doorbell_rang = false;        

//initialize doorbell DOORBELL_NUM_CORE0_TO_CORE1
static void init_doorbell(){
    multicore_doorbell_clear_current_core(DOORBELL_NUM_CORE0_TO_CORE1); //clear in case there were any left over doorbells
    irq_set_exclusive_handler(SIO_IRQ_BELL, doorbell_isr);
    irq_set_enabled(SIO_IRQ_BELL, true);
}

//take a sample when the interrupt is raised
void sample_irq(){
    int idx = buf[core1_cur_buf].idx_next;

    // acknowledge the interrupt for ALARM1 on TIMER0
    hw_set_bits(&timer_hw->intr, 1u << TIMER_INTR_ALARM_1_LSB);
    
    //buf[core1_cur_buf].arr[idx / 32] |= ((sio_hw->gpio_hi_in >> (sample_pins[0] - 32)) & 1u) << (idx % 32); //store sample in buffer
    
    uint word = idx / 32;
    uint bit = idx % 32;
    uint32_t sample = (sio_hw->gpio_hi_in >> (sample_pins[0] - 32)) & 1u;
    buf[core1_cur_buf].arr[word] = (buf[core1_cur_buf].arr[word] & ~(1u << bit)) | (sample << bit);
    
    if (buf[core1_cur_buf].idx_next + 1 >= BUF_SAMPLES){
        core1_cur_buf_full = true;
    }
    buf[core1_cur_buf].idx_next = (buf[core1_cur_buf].idx_next + 1) % BUF_SAMPLES;

    /*
    buf[core1_cur_buf][idx / 32] |= ((sio_hw->gpio_hi_in >> (sample_pins[0] - 32)) & 1u) << (idx % 32); //store sample in buffer
    idx++;
    if (idx >= BUF_LEN * 32){
        idx = 0; //reset for next buffer
        core1_cur_buf_full = true; //time to send a doorbell
    }
    */
    // reinitialize TIMER0 to fire ALARM1 after SAMPLE_TIME_US
    hardware_alarm_set_target(1, timer_hw->timerawl + SAMPLE_TIME_US);
}

// initializes TIMER0 to sample the pin at regular intervals using ALARM1
void init_sample_timer(){
    // enable ALARM1 in TIMER0
    hw_set_bits(&timer0_hw->inte, 1u << TIMER_INTE_ALARM_1_LSB);

    // set up the sample_pin_irq handler
    irq_set_exclusive_handler(TIMER0_IRQ_1, sample_irq);

    // enable TIMER0's IRQ 1
    irq_set_enabled(TIMER0_IRQ_1, true);

    // initialize TIMER0 to fire ALARM1 after SAMPLE_TIME_US
    hardware_alarm_set_target(1, timer_hw->timerawl + SAMPLE_TIME_US);
}

void init_pio(){
    /*
    https://github.com/raspberrypi/pico-examples/tree/master/pio/clocked_input
    Use this as a reference. Currently doesn't use a digital timer, it's expecting a timer from another pin.
    */
    uint offset = pio_add_program(pio0, &clocked_input_program);
    uint sm = pio_claim_unused_sm(pio0, true);
    //clocked_input_program_init(pio0, sm, offset, sample_pins[0], NUM_SAMPLE_PINS);
}

//core 1's main function used for taking samples and ringing doorbells *diiing doooong* :)
void main_core1(){
    init_sample_timer(); //initialize timer that triggers samples
    init_doorbell(); //initialize doorbell DOORBELL_NUM_CORE0_TO_CORE1
    init_pio(); //initialize pio for sampling

    for(;;){
        if (core1_cur_buf_full){
            if (!doorbell_rang){
                multicore_doorbell_set_other_core(DOORBELL_NUM_CORE1_TO_CORE0);
                doorbell_rang = true;
            }
            if (pending_core1){
                pending_core1 = false;
                core1_cur_buf ^= 1u;
                doorbell_rang = false;
                core1_cur_buf_full = false;
                buf[core1_cur_buf].idx_next = 0;
            }
        }
    }

    for(;;); //just in case :)
} 