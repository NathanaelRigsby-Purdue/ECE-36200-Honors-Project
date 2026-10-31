/*//notes core 1 samples, core 0 processes 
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

// CORE 0 FUNCTION DEFS
void init_gpio(){
    // initialize gpio pins as INPUTS 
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

void swap_read_buf_irq() {
    int filled_buf = sio_hw->doorbell_in & (1u << 1);

    // acknowledge the interrupt for ALARM1 on TIMER1
    hw_set_bits(&sio_hw->doorbell_in_clr, 1u << filled_buf);

    // swap the read buffer index
    read_buf_index = (read_buf_index + 1) % NUM_BUFFERS;

    // reinitialize TIMER1 to fire ALARM1 after SAMPLE_TIME_US us
    hardware_alarm_set_target(1, timer_hw->timerawl + SAMPLE_TIME_US);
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

    while(true) {
        while (!sio_hw->doorbell_in);



    //1. wait for fifo signal from core 1 to start processing data 

        read_buf = multicore_fifo_pop_blocking(); //<- if buf 0 or 1 was written to
        printf("read buff %x\n", read_buf);

    //2. only calculates and prints values every 0.5 seconds 
        //if (!calculate) continue;
        //calculate = false;
        buf_in_use[read_buf] = 1;

    //3. calculate freq etc, set buffer to not in use 
        //freq calc here 
        double sample_period_s = 0;
        double freq_hz = 0;

        sample_period_s = buf_time[read_buf] * 1e-6 / BUF_LEN; 

        freq_hz = calc_digital_period2(buf[read_buf], sample_period_s);

    //4. set buffer to not in use
        buf_in_use[read_buf] = 0;

    //5. print statement 
        printf("\rFrequency: %.3f\n", freq_hz);
        sleep_ms(10);
    }
}*/