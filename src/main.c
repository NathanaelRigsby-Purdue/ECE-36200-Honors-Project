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

void init_gpio(){
    // init gpio 27 as input 
    for (int gpio=27; gpio<28; gpio++){
        gpio_set_dir(gpio, GPIO_IN); 
        gpio_set_function(gpio, GPIO_FUNC_SIO);
        hw_clear_bits(&pads_bank0_hw->io[gpio], PADS_BANK0_GPIO0_ISO_BITS);
        gpio_pull_down(gpio);
    }
}

void sample_pin() {
    //Acknowledge the interrupt for ALARM0 on TIMER0.
    timer_hw->intr = 1u << 0; // clear intr directly, not hw_clear_bits
    
    uint32_t pin_val = sio_hw -> gpio_in & (1u << 27) ? 1 : 0;
    multicore_fifo_push_blocking(pin_val);

    //Make TIMER0 ALARM0 fire the interrupt again in 3 milliseconds.
    timer_hw ->alarm[0] = (timer_hw->timerawl + 1000000);
}

void init_timer() {
    //enable that input + iqr
    hw_set_bits(&timer0_hw->inte, 1u << 0); //alarm 0
    irq_set_exclusive_handler(TIMER0_IRQ_0, sample_pin);

    //irq_set_enabled
    uint num1 = TIMER0_IRQ_0;
    uint n1 = num1/32;
    uint mask1 = 1u << (num1 % 32);
    nvic_hw->icpr[n1] = mask1;
    nvic_hw->iser[n1] = mask1;

    // initialize TIMER0 to fire alarm 0 after 1 second
    timer_hw ->alarm[0] = (timer_hw->timerawl + 20000); //sets alarm after 1sec, timerawl = lower 32 bits of coutner
    // gets value adds one second to alarm 
}

void init_core1(){
    init_timer();
    for(;;){
        sample_pin();
    }
}

int main() {
    stdio_init_all();
    init_gpio();
    multicore_launch_core1(init_core1);

    int new = 0;
    uint64_t reg = 0;

    uint64_t rising_edge = reg & ~(reg >> 1);
    uint64_t time0 = 0;
    uint64_t time1 = 0;
    uint32_t period = 0;
    float freq = 0;

    printf("Hello world\n");
    while (true) {
        new = multicore_fifo_pop_blocking();
        reg = reg << 1 | new;
        rising_edge = reg & ~(reg >> 1);

        if (rising_edge & 1u) {
            time0 = time1;
            uint32_t lo = timer_hw->timelr; // Reading low latches the high value
            uint32_t hi = timer_hw->timehr;
            time1 = ((uint64_t) hi << 32u) | lo;
            period = (time1 - time0) / 1000000;
            freq = 1/period;
        }  

        //printf("Pin 27 is %x              \r", reg);
        printf("Period is %u s          \r", period);
        printf("Frequency is %.5f Hz", freq);
        fflush(stdout);
        sleep_ms(100);
    }

    
    return 0;
}