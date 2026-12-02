// //ONLY INCLUDE WHAT WE NEED
// #include <stdio.h>
// #include <stdbool.h>
// #include "pico/stdlib.h"
// #include "hardware/timer.h"
// #include "hardware/irq.h"
// //#include "hardware/adc.h" will need later for analog signals
// #include "pico/multicore.h"
// #include "parameters.h"
// #include "shared_buf.h" //this is where the shared buffers are defined
// #include "core1.h" // links core1.c to core0.c
// #include "process_funcs.h"
// #include "peripherals.h"
// #include "test_waves.h"
// #include <math.h>


// const uint32_t sample_pins[] = { 35, 36, 37, 38 };

// /*
// * CORE 0 FUNCTIONS 
// * Read from a buffer -> calculate parameters  
// * change flags 
// * Mssg other core using doorbell
// */

// //////////////////////////////////////////////////////////////////////////////
// // uint core0_cur_buf = 1; //buffer core 0 will read from 
// // bool pending_core0 = false; //can core0 change buffers
// // bool pending_core1;
// // bool print = false; //should core 0 print
// // bool first_time = true;
// uint core0_cur_buf = 1;                   
// bool first_time = true;                   
// volatile bool pending_core0 = false;   
// volatile bool core0_busy = false;   
// static volatile bool print = false;        
// //////////////////////////////////////////////////////////////////////////////

// // handle a doorbell by setting pending flag to true, when core 1 rings core0's doorbell sets penging flag on core0 to true 
// // when core0 pending set to true, core1 finished writting to buffer

// void doorbell_isr(void) {
//     if (get_core_num() == 0) {
//         multicore_doorbell_clear_current_core(DOORBELL_NUM_CORE1_TO_CORE0);
//         pending_core0 = true; //core1 done writting to buffer
//     } else {
//         multicore_doorbell_clear_current_core(DOORBELL_NUM_CORE0_TO_CORE1);
//         pending_core1 = true; //core0 done reading from buffer 
//     }
// }

// //initialize doorbell DOORBELL_NUM_CORE1_TO_CORE0
// static void init_doorbell() {
//     multicore_doorbell_clear_current_core(DOORBELL_NUM_CORE1_TO_CORE0); //clear in case there were any left over doorbells
//     irq_set_exclusive_handler(SIO_IRQ_BELL, doorbell_isr);
//     irq_set_enabled(SIO_IRQ_BELL, true);
// }

// // sets print flag to true every 0.5 sec 
// void print_irq(){
//     // acknowledge the interrupt for ALARM0 on TIMER0
//     hw_set_bits(&timer_hw->intr, 1u << 0);

//     //set print var to true
//     print = true; 

//     // reinitialize TIMER0 to fire ALARM0 after PRINT_TIME_US us
//     hardware_alarm_set_target(0, timer_hw->timerawl + PRINT_TIME_US);
// }

// // initalizes alarm 0 in timer 0 for print 
// void init_print_timer() {
//     // initializes the timer to sample the pin at regular intervals use for print statement
//     // enable ALARM0 in TIMER0
//     hw_set_bits(&timer0_hw->inte, 1u << 0);

//     // set up the sample_pin_irq handler
//     irq_set_exclusive_handler(TIMER0_IRQ_0, print_irq);

//     // enable TIMER0's IRQ 0
//     irq_set_enabled(TIMER0_IRQ_0, true);

//     // initialize TIMER0 to fire ALARM0 after 1 second
//     hardware_alarm_set_target(0, timer_hw->timerawl + PRINT_TIME_US);
// }

// // //initalize gpio sample pins as inputs
// // void init_gpio(){
// //     for (uint sample_pin_index = 0; sample_pin_index < NUM_SAMPLE_PINS; sample_pin_index++){
// //         gpio_init(sample_pins[sample_pin_index]);
// //         gpio_set_function(sample_pins[sample_pin_index], GPIO_FUNC_PIO0);
// //     }
// // }

// //add if analog or digital core 
// int main(){
//     stdio_init_all();
//     //init_gpio();
//     init_print_timer();
//     init_doorbell();
//     init_rotary_encoders();
//     init_rotary_encoders_irq();
    
//     //init_input_gpio();
//     //init_input_timer();

//     multicore_launch_core1(main_core1);

//     setbuf(stdout, NULL);

//     sleep_ms(5000);

//     printf("Hello World\n");

//     //double period_s = 0;
//     //double freq = 0;
    
//     //test_display_wave();

//     init_spi_lcdtft_7seg();
//     display_init_dma();
//     lcdtft_init();

//     /*uint16_t __attribute__((aligned(16))) msg[8] = {
//         (0) | (0x3F << 8), // seven-segment value of 0
//         (1) | (0x06 << 8), // seven-segment value of 1
//         (2) | (0x5B << 8), // seven-segment value of 2
//         (3) | (0x4F << 8), // seven-segment value of 3
//         (4) | (0x66 << 8), // seven-segment value of 4
//         (5) | (0x6D << 8), // seven-segment value of 5
//         (6) | (0x7D << 8), // seven-segment value of 6
//         (7) | (0x07 << 8), // seven-segment value of 7
//     };*/

//     char msg[10];
    
//     while (true) {
//         double period_s = 0;
//         static double freq = 0;

//         // initial conditions: start core0 at buffer 1, core 1 buffer 0, 
//         // if core0 gets to print before core1 sets pending will print 0 Hz
//         //1. after inital core 1 cycle, b0 full set of data, core0 now pending 
//         //2. pending -> doorbell + flip buffers, clears all flags -> if print, calculate values    
        
        
//         // if (pending_core0){
//         //     //ring doorbell
//         //     if (!first_time){
//         //         multicore_doorbell_set_other_core(DOORBELL_NUM_CORE0_TO_CORE1);
//         //     }

//         //     //flip buffers
//         //     first_time = false;
//         //     core0_cur_buf ^= 1u;
//         //     pending_core0 = false;
//         // }

//         // if (print){
//         //     print = false;
//         //     period_s = calc_digital_period2(buf[core0_cur_buf].arr, BUF_SAMPLES* SAMPLE_TIME_US) / 1000000; // calculate values
//         //     freq = 1 / period_s;
            
//         //     printf("Period is %.3lf s.\n", period_s);
//         //     printf("Frequency is %.3lf Hz.\n", freq);
//         // }
        

//         int exp_true = log10(freq);
//         if (exp_true < 0) exp_true = 0;
//         int exp_vis = 3 * (exp_true / 3);
//         double mantissa = freq / pow(10, exp_vis);
//         snprintf(msg, sizeof(msg), "%4.*fE%dHZ", 3 - (exp_true % 3), mantissa, exp_vis);
//         display_set_msg(msg);
//         //simulate_three_body_problem();
//         //test_display_wave();

//         if (pending_core0 && !core0_busy){
//             pending_core0 = false;

//             if (!first_time){
//                 core0_cur_buf ^= 1u;   
//             }
//             first_time = false;

//             //allow swapping!
//             pending_core1 = true;
//             multicore_doorbell_set_other_core(DOORBELL_NUM_CORE0_TO_CORE1);
//         }

//         if (print){
//             print = false;
//             core0_busy = true;
//             pending_core1 = false;

//             //printf("buffer %d first thing is: %x\n", core0_cur_buf, buf[0].arr[0]);
//             //printf("buffer %d second thing is: %x\n", core0_cur_buf,buf[0].arr[1]);
    
//             //period_s = calc_digital_period(buf[core0_cur_buf].arr, BUF_SAMPLES / SAMPLE_RATE) / 1000000.0;
//             //freq = (period_s > 0.0) ? (1.0 / period_s) : 0.0;
            
//             core0_busy = false;
//             pending_core1 = true;

//             //printf("Period is %.3lf s.\n", period_s);
//             //printf("Frequency is %.3lf Hz.\n", freq);
//         }

//         display_wave_digital(buf[core0_cur_buf].arr, BUF_LEN);

//     //     /*printf("Rotation: %d, Held: %d\n", rotary_encoder[1].rotation, rotary_encoder[1].held);
//     //     sleep_ms(1000);*/
//     }
//     for(;;);
    
//     return 0;
// }