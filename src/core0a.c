//ONLY INCLUDE WHAT WE NEED
//#include <stdio.h>
//#include <stdbool.h>
//#include "pico/stdlib.h"
//#include "hardware/timer.h"
//#include "hardware/irq.h"
//#include "pico/multicore.h"
//#include "parameters.h"
//#include "shared_buf.h" //this is where the shared buffers are defined
//#include "core1.h" // links core1.c to core0.c
//#include "process_funcs.h"
//#include "peripherals.h"
//#include "user_input.h"
//#include <math.h>

//const uint32_t sample_pins[] = { 35, 36, 37, 38 };

/*
* CORE 0 FUNCTIONS 
* Read from a buffer -> calculate parameters  
* change flags 
* Mssg other core using doorbell
*/

//////////////////////////////////////////////////////////////////////////////
//uint core0_cur_buf = 1;                                
//volatile bool pending_core0 = false;   
//static volatile bool print = false;        
//////////////////////////////////////////////////////////////////////////////

// handle a doorbell by setting pending flag to true, when core 1 rings core0's doorbell sets penging flag on core0 to true 
// when core0 pending set to true, core1 finished writting to buffer

/*void doorbell_isra(void) {
    if (get_core_num() == 0) {
        multicore_doorbell_clear_current_core(DOORBELL_NUM_CORE1_TO_CORE0);
        pending_core0 = true; //core1 done writting to buffer
    } else {
        multicore_doorbell_clear_current_core(DOORBELL_NUM_CORE0_TO_CORE1);
        pending_core1 = true; //core0 done reading from buffer 
    }
}

//initialize doorbell DOORBELL_NUM_CORE1_TO_CORE0
static void init_doorbella() {
    multicore_doorbell_clear_current_core(DOORBELL_NUM_CORE1_TO_CORE0); //clear in case there were any left over doorbells
    irq_set_exclusive_handler(SIO_IRQ_BELL, doorbell_isr);
    irq_set_enabled(SIO_IRQ_BELL, true);
}

// sets print flag to true every 0.5 sec 
void print_irqa(){
    // acknowledge the interrupt for ALARM0 on TIMER0
    hw_set_bits(&timer_hw->intr, 1u << 0);

    //set print var to true
    print = true; 

    // reinitialize TIMER0 to fire ALARM0 after PRINT_TIME_US us
    hardware_alarm_set_target(0, timer_hw->timerawl + PRINT_TIME_US);
}

// initalizes alarm 0 in timer 0 for print 
void init_print_timera() {
    // initializes the timer to sample the pin at regular intervals use for print statement
    // enable ALARM0 in TIMER0
    hw_set_bits(&timer0_hw->inte, 1u << 0);

    // set up the sample_pin_irq handler
    irq_set_exclusive_handler(TIMER0_IRQ_0, print_irqa);

    // enable TIMER0's IRQ 0
    irq_set_enabled(TIMER0_IRQ_0, true);

    // initialize TIMER0 to fire ALARM0 after 1 second
    hardware_alarm_set_target(0, timer_hw->timerawl + PRINT_TIME_US);
}

//add if analog or digital core 
int maina(){
    stdio_init_all();
    init_print_timer();
    init_doorbell();
    rotenc_init();
    rotenc_init_irq();
    multicore_launch_core1(main_core1);

    uart_config uart_type = {
        .baud = 1000000,
        .data_size = 8,
        .parity = UART_PARITY_NONE,
        .stop = 1
    };

    buf_stats stats[2];

    setbuf(stdout, NULL);

    sleep_ms(500);

    ssd_init_spi();
    ssd_init_pio_dma();

    tftlcd_init_spi();
    tftlcd_init();

    leds_init();

    keypad_init_pins();
    keypad_init_timer();

    disp_init_channels();
    disp_init_channel(0, true, false, &buf[0], &buf[1], 35);
    disp_info_all();

    char msg[10];
        
    while (true) {
        process_nav_input();

        leds_write((display_channels[0].is_enabled << 0) | (display_channels[1].is_enabled << 1) | (display_channels[2].is_enabled << 2) | (display_channels[3].is_enabled << 3));

        if (print) printf("ds");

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
            update_buf_stats(&buf[core0_cur_buf], &stats[core0_cur_buf]);
            /*printf("CH0 Period: %.4f us, Frequency: %.4f Hz, Duty Cycle: %.4f%%\n", 
                stats[core0_cur_buf].ch[0].period, 
                stats[core0_cur_buf].ch[0].freq, 
                stats[core0_cur_buf].ch[0].duty_cycle
            );*/
            /*printf("CH2 Period: %.4f us, Frequency: %.4f Hz, Duty Cycle: %.4f%%\n", 
                stats[core0_cur_buf].ch[2].period, 
                stats[core0_cur_buf].ch[2].freq, 
                stats[core0_cur_buf].ch[2].duty_cycle
            );*/
            //uart_logic_analyzer()
/*
            int exp_true = log10(stats[core0_cur_buf].ch[0].freq);
            if (exp_true < 0) exp_true = 0;
            int exp_vis = 3 * (exp_true / 3);
            double mantissa = stats[core0_cur_buf].ch[0].freq / pow(10, exp_vis);
            snprintf(msg, sizeof(msg), "%4.*fE%dHZ", 3 - (exp_true % 3), mantissa, exp_vis);
            ssd_set_msg(msg);

            if (disp_mode == DISPMODE_ALL)
                disp_waves_all(core0_cur_buf);
            else if (disp_mode == DISPMODE_CHZOOM)
                disp_wave_zoom(selected_ch, core0_cur_buf);
        }

        //display_wave_digital(buf[core0_cur_buf].arr, BUF_LEN);

    //     /*printf("Rotation: %d, Held: %d\n", rotary_encoder[1].rotation, rotary_encoder[1].held);
    //     sleep_ms(1000);*/
    /*
    }
    for(;;);
    
    return 0;
}*/

/*int main343() {
    stdio_init_all();
    init_gpio();
    init_print_timer();
    init_doorbell();
    init_rotary_encoders();
    init_rotary_encoders_irq();
    
    //init_input_gpio();
    //init_input_timer();

    multicore_launch_core1(main_core1);

    uart_config uart_type = {
        .baud = 1000000,
        .data_size = 8,
        .parity = UART_PARITY_NONE,
        .stop = 1
    };

    buf_stats stats[2];

    setbuf(stdout, NULL);

    sleep_ms(500);

//     printf("Hello World\n");

    
    //test_display_wave();

    init_spi_lcdtft_7seg();
    display_init_dma();
    lcdtft_init();

    char msg[10];
    while (true) {
        double period_s = 0;
        static double freq = 0;

        int exp_true = log10(freq);
        if (exp_true < 0) exp_true = 0;
        int exp_vis = 3 * (exp_true / 3);
        double mantissa = freq / pow(10, exp_vis);
        snprintf(msg, sizeof(msg), "%4.*fE%dHZ", 3 - (exp_true % 3), mantissa, exp_vis);
        display_set_msg(msg);
        //simulate_three_body_problem();
        //test_display_wave();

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
            update_buf_stats(&buf[core0_cur_buf], &stats[core0_cur_buf]);
            printf("CH0 Period: %.4f us, Frequency: %.4f Hz, Duty Cycle: %.4f%%\n", 
                stats[core0_cur_buf].ch[0].period, 
                stats[core0_cur_buf].ch[0].freq, 
                stats[core0_cur_buf].ch[0].duty_cycle
            );
            printf("CH2 Period: %.4f us, Frequency: %.4f Hz, Duty Cycle: %.4f%%\n", 
                stats[core0_cur_buf].ch[2].period, 
                stats[core0_cur_buf].ch[2].freq, 
                stats[core0_cur_buf].ch[2].duty_cycle
            );
            //uart_logic_analyzer()

        }

        display_wave_digital(buf[core0_cur_buf].arr, BUF_LEN);

    //     printf("Rotation: %d, Held: %d\n", rotary_encoder[1].rotation, rotary_encoder[1].held);
    //     sleep_ms(1000);
    }
    for(;;);
    
    return 0;
}*/