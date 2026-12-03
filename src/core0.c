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
#include "peripherals.h"
#include "test_waves.h"
#include "user_input.h"
#include <math.h>


const uint32_t sample_pins[] = { 35 };

/*
* CORE 0 FUNCTIONS 
* Read from a buffer -> calculate parameters  
* change flags 
* Mssg other core using doorbell
*/

//////////////////////////////////////////////////////////////////////////////
// uint core0_cur_buf = 1; //buffer core 0 will read from 
// bool pending_core0 = false; //can core0 change buffers
// bool pending_core1;
// bool print = false; //should core 0 print
// bool first_time = true;
uint core0_cur_buf = 1;                   
bool first_time = true;                   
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

//initalize gpio sample pins as inputs
void init_gpio(){
    for (uint sample_pin_index = 0; sample_pin_index < NUM_SAMPLE_PINS; sample_pin_index++){
        gpio_init(sample_pins[sample_pin_index]);
        gpio_set_function(sample_pins[sample_pin_index], GPIO_FUNC_PIO0);
    }
}

int main(){
    stdio_init_all();
    init_gpio();
    init_print_timer();
    init_doorbell();
    rotenc_init();
    rotenc_init_irq();
    
    init_input_gpio();
    init_input_timer();

    multicore_launch_core1(main_core1);

    setbuf(stdout, NULL);

    sleep_ms(5000);

    printf("Hello World\n");

    //double period_s = 0;
    //double freq = 0;
    
    //test_display_wave();

    ssd_init_spi();
    //ssd_init_dma();
    ssd_init_pio_dma();
    //ssd_start_refresh();

    tftlcd_init_spi();
    tftlcd_init();

    /*LCD_Clear(GREEN);
    sleep_ms(5000);*/

    leds_init();

    keypad_init_pins();
    keypad_init_timer();

    char msg[10];
    uint16_t value;

    /*int sin_vals[2000] = {0};
    for (int i = 0; i < 2000 * 32; i++) {
        sin_vals[i / 32] ^= ((bool)((sin(i / 100.f) > 0)) << (i % 32));
    }*/

    disp_init_channels();
    //disp_init_channel(0, true, false, sin_vals, sin_vals, 35);//buf[0].arr, buf[1].arr, 35);
    disp_init_channel(0, true, false, buf[0].arr, buf[1].arr, 35);
    disp_info_all();

    while (true) {
        double period_s = 0;
        static double freq = 0;

        // initial conditions: start core0 at buffer 1, core 1 buffer 0, 
        // if core0 gets to print before core1 sets pending will print 0 Hz
        //1. after inital core 1 cycle, b0 full set of data, core0 now pending 
        //2. pending -> doorbell + flip buffers, clears all flags -> if print, calculate values    
        
        
        // if (pending_core0){
        //     //ring doorbell
        //     if (!first_time){
        //         multicore_doorbell_set_other_core(DOORBELL_NUM_CORE0_TO_CORE1);
        //     }

        //     //flip buffers
        //     first_time = false;
        //     core0_cur_buf ^= 1u;
        //     pending_core0 = false;
        // }

        // if (print){
        //     print = false;
        //     period_s = calc_digital_period2(buf[core0_cur_buf].arr, BUF_SAMPLES* SAMPLE_TIME_US) / 1000000; // calculate values
        //     freq = 1 / period_s;
            
        //     printf("Period is %.3lf s.\n", period_s);
        //     printf("Frequency is %.3lf Hz.\n", freq);
        // }
        

        int exp_true = log10(freq);
        if (exp_true < 0) exp_true = 0;
        int exp_vis = 3 * (exp_true / 3);
        double mantissa = freq / pow(10, exp_vis);
        snprintf(msg, sizeof(msg), "%4.*fE%dHZ", 3 - (exp_true % 3), mantissa, exp_vis);
        //snprintf(msg, sizeof(msg), "-132");
        ssd_set_msg(msg);
        //simulate_three_body_problem();
        //test_display_wave();
        //printf("%s\n", msg);
    
        static CH selected_ch_prev = CH_NONE;
        process_nav_input();
        //if (selected_ch != selected_ch_prev)
            //tftlcd_display_select_box(selected_ch_prev, true);
        //tftlcd_display_select_box(selected_ch, false);
        selected_ch_prev = selected_ch;

        //tftlcd_display_select_box(0, false);
        //tftlcd_display_select_box(1, false);
        //tftlcd_display_select_box(2, false);
        //tftlcd_display_select_box(3, false);

        leds_write((display_channels[0].is_enabled << 0) | (display_channels[1].is_enabled << 1) | (display_channels[2].is_enabled << 2) | (display_channels[3].is_enabled << 3));


        if (!pending_core0) continue; //pending flag set from core 0
        //1. if pending core 0 switch buffer 
        pending_core0 = false;
        core0_cur_buf ^= 1u;

        //2. wait until print (0.5s) calc and print
        while (!print);
        print = false;
        period_s = calc_digital_period(buf[core0_cur_buf].arr, BUF_SAMPLES* SAMPLE_TIME_US) / 1000000; // calculate values
        freq = 1 / period_s;
        if (isinf(freq)) freq = 0;

        //printf("Period is %.3lf s.\n", period_s);
        //printf("Frequency is %.3lf Hz.\n", freq);

        //disp_draw_channels(core0_cur_buf);
        //tftlcd_display_wave(0, false, buf[core0_cur_buf].arr, BUF_LEN);
        //tftlcd_display_wave_info(0, 35, false);
        //tftlcd_display_wave(1, false, buf[core0_cur_buf].arr, BUF_LEN);
        //tftlcd_display_wave_info(1, 36, false);
        //tftlcd_display_wave(2, false, buf[core0_cur_buf].arr, BUF_LEN);
        //tftlcd_display_wave_info(2, 37, false);
        //tftlcd_display_wave(3, false, buf[core0_cur_buf].arr, BUF_LEN);
        //tftlcd_display_wave_info(3, 38, false);
        //disp_waves(core0_cur_buf);
        if (disp_mode == DISPMODE_ALL)
            disp_waves_all(core0_cur_buf);
        else if (disp_mode == DISPMODE_CHZOOM)
            disp_wave_zoom(selected_ch, core0_cur_buf);

        //printf("selected_ch: %d\n", selected_ch);

        //if (!key_pop(&value)) printf("%c: %d\n", value & 0xff, value >> 8);
        
        //3. ring doorbell
        multicore_doorbell_set_other_core(DOORBELL_NUM_CORE0_TO_CORE1);


    //     /*printf("Rotation: %d, Held: %d\n", rotary_encoder[1].rotation, rotary_encoder[1].held);
    //     sleep_ms(1000);*/
    }
    for(;;);
    
    return 0;
}