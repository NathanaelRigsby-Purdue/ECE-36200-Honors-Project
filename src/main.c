// #include <stdio.h>
// #include <string.h>
// #include <stdbool.h>
// #include "pico/stdlib.h"
// //#include "hardware/timer.h"
// //#include "hardware/irq.h"
// //#include "hardware/adc.h"
// //#include "hardware/dma.h"
// ////#include "hardware/xosc.h"
// #include "pico/multicore.h"
// ////#include "hardware/regs/clocks.h"
// ////#include "hardware/clocks.h"
// //#include "pico/runtime_init.h"
// ////#include "hardware/pwm.h"
// //#include "queue.h"
// ////#include "hardware/spi.h"
// #include "parameters.h"
// #include "test.c"

// //////////////////////////////////////////////////////////////////////////////

// // Constants/Config

// /*#define NUM_SAMPLE_PINS 1
// const uint sample_pins[] = { 31 };
// */
// // #define SAMPLE_TIME_US 10 //100k Hz freq 
// // #define DOUBLE_BUFF_BYTES 10240

// //////////////////////////////////////////////////////////////////////////////

// // Core 1

// void sample_pin_irq();
// void init_sample_timer();
// void main_core1();

// uint32_t pin27_reg = 0u;
// uint32_t pin27_shift_count = 0u;

// // samples the pin
// void sample_pin_irq() {
//     // acknowledge the interrupt for ALARM0 on TIMER0
//     hw_set_bits(&timer_hw->intr, 1u << 0);

//     // push the pin's value (0/1) to the intercore fifo
//     pin27_reg = (pin27_reg << 1) | gpio_get(sample_pins[0]);
//     pin27_shift_count++;
//     if (pin27_shift_count % (8 * sizeof(pin27_reg)) == 0)
//         multicore_fifo_push_blocking(pin27_reg);

//     // reinitialize TIMER0 to fire ALARM0 after SAMPLE_TIME_US us
//     hardware_alarm_set_target(0, timer_hw->timerawl + SAMPLE_TIME_US);
// }

// // initializes the timer to sample the pin at regular intervals
// void init_sample_timer() {
//     // enable ALARM0 in TIMER0
//     hw_set_bits(&timer0_hw->inte, 1u << 0);

//     // set up the sample_pin_irq handler
//     irq_set_exclusive_handler(TIMER0_IRQ_0, sample_pin_irq);

//     // enable TIMER0's IRQ 0
//     irq_set_enabled(TIMER0_IRQ_0, true);

//     // initialize TIMER0 to fire ALARM0 after 1 second
//     hardware_alarm_set_target(0, timer_hw->timerawl + 1000000);
// }

// // main routine for core1
// void main_core1() {
//     // initialize the timer to sample the pin at regular intervals
//     init_sample_timer();

//     // loop forever (avoids core1 exiting)
//     while (true) {}
// }

// //////////////////////////////////////////////////////////////////////////////

// // Core 0

// void init_gpio();
// int main();

// void init_gpio(){
//     // initialize gpio 27 as input
//     for (uint sample_pin_index = 0; sample_pin_index < NUM_SAMPLE_PINS; sample_pin_index++){
//         gpio_set_dir(sample_pins[sample_pin_index], GPIO_IN); 
//         gpio_set_function(sample_pins[sample_pin_index], GPIO_FUNC_SIO);
//         hw_clear_bits(&pads_bank0_hw->io[sample_pins[sample_pin_index]], PADS_BANK0_GPIO0_ISO_BITS);
//         gpio_pull_down(sample_pins[sample_pin_index]);
//     }
// }


// int main() {
//     stdio_init_all();
//     init_gpio();
//     multicore_launch_core1(main_core1);

//     uint64_t reg = 0u;
//     uint32_t rising_edge = 0u;
//     uint32_t leading_index = 0u;
//     uint64_t time0 = 0u, time1 = 0u;
//     float period = 0;
//     float freq = 0;

//     printf("Hello world\n");
//     for (uint i = 0;; i++) {
//         reg = reg << 32 | multicore_fifo_pop_blocking();
//         rising_edge = reg & ~(reg >> 1);

//         if (rising_edge) {
//             leading_index = 8 * sizeof(rising_edge) - 1 - __builtin_clz(rising_edge);
//             time1 = time0;
//             time0 = timer_hw->timerawl - leading_index * SAMPLE_TIME_US;
//             rising_edge ^= 1 << leading_index;
//             if (rising_edge) {
//                 leading_index = 8 * sizeof(rising_edge) - 1 - __builtin_clz(rising_edge);
//                 time1 = time0;
//                 time0 = timer_hw->timerawl - leading_index * SAMPLE_TIME_US;
//             }

//             period = (time0 - time1) / 1000000.f;
//             freq = 1.0/period;
//         }

//         /*
//         if (rising_edge & 1u) {
//             time0 = time1;
//             uint32_t lo = timer_hw->timelr; // Reading low latches the high value
//             uint32_t hi = timer_hw->timehr;
//             time1 = ((uint64_t) hi << 32u) | lo;
//             period = (time1 - time0) / 1000000.0;
//             freq = 1.0/period;
//         }
//         */

//         if (i % 256 == 0) {
//             //printf("Pin 27 is %x              \r", reg);
//             printf("Reg is %x\n", pin27_reg);
//             printf("Period is %f s\n", period);
//             printf("Frequency is %.5f Hz\n\n", freq);
//             fflush(stdout);
//             sleep_ms(100);
//         }
//     }

    
//     return 0;
// }