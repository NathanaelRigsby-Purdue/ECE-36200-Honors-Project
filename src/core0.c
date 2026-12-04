//ONLY INCLUDE WHAT WE NEED
#include <stdio.h>
#include <stdbool.h>
#include "pico/stdlib.h"
#include "hardware/timer.h"
#include "hardware/irq.h"
#include "pico/multicore.h"
#include "parameters.h"
#include "shared_buf.h" //this is where the shared buffers are defined
#include "core1.h" // links core1.c to core0.c
#include "process_funcs.h"
#include "peripherals.h"
#include <math.h>

//analog includes 
#include "hardware/adc.h"
#include "hardware/dma.h"
#include "analog.h"
#include "arm_math.h"
#include "tusb.h"
#include "usbtmc_app.h"
#include "USB_queue_linker.h"


const uint32_t sample_pins[] = { 35, 36, 37, 38 };

/*
* CORE 0 FUNCTIONS 
* Read from a buffer -> calculate parameters  
* change flags 
* Mssg other core using doorbell
*/

//////////////////////////////////////////////////////////////////////////////
uint core0_cur_buf = 1;                                
volatile bool pending_core0 = false;   
static volatile bool print = false;        
//////////////////////////////////////////////////////////////////////////////

// handle a doorbell by setting pending flag to true, when core 1 rings core0's doorbell sets penging flag on core0 to true 
// when core0 pending set to true, core1 finished writting to buffer

void doorbell_isr(void) {
    if (get_core_num() == 0) {
        multicore_doorbell_clear_current_core(DOORBELL_NUM_CORE1_TO_CORE0);
        pending_core0 = true; //core1 done writting to buffer
    } else {
        multicore_doorbell_clear_current_core(DOORBELL_NUM_CORE0_TO_CORE1);
        pending_core1 = true; //core0 done reading from buffer 
    }
}

//initialize doorbell DOORBELL_NUM_CORE1_TO_CORE0
static void init_doorbell() {
    multicore_doorbell_clear_current_core(DOORBELL_NUM_CORE1_TO_CORE0); //clear in case there were any left over doorbells
    irq_set_exclusive_handler(SIO_IRQ_BELL, doorbell_isr);
    irq_set_enabled(SIO_IRQ_BELL, true);
}

// sets print flag to true every 0.5 sec 
void print_irq(){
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
    irq_set_exclusive_handler(TIMER0_IRQ_0, print_irq);

    // enable TIMER0's IRQ 0
    irq_set_enabled(TIMER0_IRQ_0, true);

    // initialize TIMER0 to fire ALARM0 after 1 second
    hardware_alarm_set_target(0, timer_hw->timerawl + PRINT_TIME_US);
}

//add if analog or digital core 
void digital_main(){
    stdio_init_all();

    init_print_timer();
    init_doorbell();

    multicore_launch_core1(digital_main_core1);

    // Rotary Encoders
    rotenc_init();
    rotenc_init_irq();
    // 7-Segment Display
    ssd_init_spi();
    ssd_init_pio_dma();
    // TFT LCD Display
    tftlcd_init_spi();
    tftlcd_init();
    // LEDs
    leds_init();
    // Keypad
    keypad_init_pins();
    keypad_init_timer();

    init_user_input(&core0_cur_buf);

    setbuf(stdout, NULL);

    uart_config uart_type = {
        .baud = 1000000,
        .data_size = 8,
        .parity = UART_PARITY_NONE,
        .stop = 1
    };

    buf_stats stats[2];
    static uint32_t mini_bufs0[NUM_SAMPLE_PINS][BUF_LEN / NUM_SAMPLE_PINS] = {0};
    static uint32_t mini_bufs1[NUM_SAMPLE_PINS][BUF_LEN / NUM_SAMPLE_PINS] = {0};

    disp_init_channels();
    disp_init_channel(0, true, false, mini_bufs0[0], mini_bufs1[0], 35);
    disp_init_channel(1, true, false, mini_bufs0[1], mini_bufs1[1], 36);
    disp_init_channel(2, false, false, mini_bufs0[2], mini_bufs1[2], 37);
    disp_init_channel(3, false, false, mini_bufs0[3], mini_bufs1[3], 38);

    sleep_ms(STARTUP_IDLE_TIME_MS);
    
    while (true) {

        leds_write((display_channels[0].is_enabled << 0) | (display_channels[1].is_enabled << 1) | (display_channels[2].is_enabled << 2) | (display_channels[3].is_enabled << 3));
        process_nav_input();

        if (pending_core0){
            pending_core0 = false;

            //allow swapping!
            core0_cur_buf ^= 1;
            multicore_doorbell_set_other_core(DOORBELL_NUM_CORE0_TO_CORE1);
        }

        if (print){
            print = false;
    
            //put things to print/display here
            // PRINT THIS
            update_buf_stats(&buf[core0_cur_buf], &stats[core0_cur_buf], (core0_cur_buf == 1) ? mini_bufs1 : mini_bufs0);
            for (int i = 0; i < 4; i++)
                printf("CH%d Period: %.9f ns, Frequency: %.3f Hz, Duty Cycle: %.2f%%\n", 
                    i,
                    stats[core0_cur_buf].ch[i].period,
                    stats[core0_cur_buf].ch[i].freq,
                    stats[core0_cur_buf].ch[i].duty_cycle
                );
            printf("\n");

            simulate_nav(core0_cur_buf);

            ssd_disp_calc(display_channels[selected_ch].is_enabled, stats[core0_cur_buf].ch[(selected_ch < CH_1 || selected_ch > CH_4) ? 0 : selected_ch]);
            
            //uart_logic_analyzer()
        }
    }
    for(;;);
    
    return 0;
}

void main() {
    digital_main();
}