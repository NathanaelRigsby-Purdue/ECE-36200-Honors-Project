//ONLY INCLUDE WHAT WE NEED
#include <stdio.h>
#include <stdbool.h>
#include "pico/stdlib.h"
#include "hardware/timer.h"
#include "hardware/irq.h"
#include "hardware/pio.h"
//#include "hardware/adc.h" will need later for analog signals
#include "hardware/dma.h"
#include "hardware/clocks.h"
#include "pico/multicore.h"
#include "parameters.h"
#include "shared_buf.h" //this is where the shared buffers are defined
#include "core1.h"
#include "sample_pins.pio.h"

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
static volatile bool dma_done = false;
static bool doorbell_rang = false;      
static PIO g_pio = pio0; //get it? g_pio like gpio ha ha ha i'm so funny
static uint sm = 0;  
static uint dma_chan[2];
static uint32_t word_count;     

//initialize doorbell DOORBELL_NUM_CORE0_TO_CORE1
static void init_doorbell(){
    multicore_doorbell_clear_current_core(DOORBELL_NUM_CORE0_TO_CORE1); //clear in case there were any left over doorbells
    irq_set_exclusive_handler(SIO_IRQ_BELL, doorbell_isr);
    irq_set_enabled(SIO_IRQ_BELL, true);
}

static void dma_buffer_filled_isr(){
    uint cur_chan = dma_chan[core1_cur_buf];

    if (dma_hw -> ints0 & (1u << cur_chan)){
        dma_hw -> ints0 = (1u << cur_chan);
        dma_done;
        core1_cur_buf_full = true;
    }
}

void init_pio(PIO pio, uint state_machine, uint base_pin){
    g_pio = pio;
    sm = state_machine;
    
    for(int i = 0; i < NUM_SAMPLE_PINS; i++){
        pio_gpio_init(pio, base_pin + i);
    }
    pio_sm_set_consecutive_pindirs(pio, sm, base_pin, NUM_SAMPLE_PINS, false); //set to input for sampling

    //load program
    uint offset = pio_add_program(pio, &sample_pins_program);

    //configuration settings for the pio program
    pio_sm_config config = sample_pins_program_get_default_config(offset);
    sm_config_set_in_pins(&config, base_pin);

    //configure input shifter to get 32 bits
    sm_config_set_in_shift(&config, false, true, 32);

    //set clock division for sample frequency (VERY IMPORTANT PART)
    float clock_div = (float) clock_get_hz(clk_sys) / SAMPLE_RATE;
    sm_config_set_clkdiv(&config, clock_div);

    pio_sm_init(pio, sm, offset, &config);
    pio_sm_set_enabled(pio, sm, true);
}

void init_pio_dma(PIO pio, uint sm){
    word_count = BUF_SAMPLES / 32u;
    uint dreq = pio_get_dreq(pio, sm, false);

    //initialize 2 dmas
    for(int i = 0; i < 2; i++){
        dma_chan[i] = dma_claim_unused_channel(true);
        dma_channel_config config = dma_channel_get_default_config(dma_chan[i]);

        //set up all dma settings
        channel_config_set_transfer_data_size(&config, DMA_SIZE_32);
        channel_config_set_read_increment(&config, false);
        channel_config_set_write_increment(&config, true);
        channel_config_set_dreq(&config, dreq);
        channel_config_set_ring(&config, true, DMA_RING_SIZE);
        channel_config_set_chain_to(&config, dma_chan[i]);

        dma_channel_configure(dma_chan[i], &config, buf[i].arr, &pio -> rxf[sm], word_count, false);
        dma_channel_set_irq0_enabled(dma_chan[i], true);
    }

    irq_set_exclusive_handler(DMA_IRQ_0, dma_buffer_filled_isr);
    irq_set_enabled(DMA_IRQ_0, true);

    core1_cur_buf = 0;
    dma_done = false;
    core1_cur_buf_full = false;
    dma_channel_set_write_addr(dma_chan[0], buf[0].arr, false);
    dma_channel_set_trans_count(dma_chan[0], word_count, false);
    dma_channel_start(dma_chan[0]); //trigger first one
}

void swap_buffers(){
    uint old_channel = dma_chan[core1_cur_buf];
    uint new_buf = core1_cur_buf ^ 1u;
    uint new_channel = dma_chan[new_buf];

    dma_hw -> ch[old_channel].ctrl_trig &= ~(1u << 0); //disable old channel

    while (dma_channel_is_busy(old_channel)) tight_loop_contents();
    dma_hw -> ints0 = (1u << old_channel);

    //get the old channel ready to write again
    dma_channel_set_write_addr(old_channel, buf[core1_cur_buf].arr, false);
    dma_channel_set_trans_count(old_channel, word_count, false);

    //switch flags
    core1_cur_buf = new_buf;
    buf[core1_cur_buf].idx_next = 0;
    core1_cur_buf_full = false;
    dma_done = false;
    doorbell_rang = false;
    pending_core1 = false;

    //enable new dma
    dma_channel_set_write_addr(new_channel, buf[core1_cur_buf].arr, false);
    dma_channel_set_trans_count(new_channel, word_count, false);
    dma_hw -> ch[new_channel].ctrl_trig |= (1u << 0);
}

uint32_t test_pio(){
    return pio_sm_get_blocking(g_pio, sm);
}

//core 1's main function used for taking samples and ringing doorbells *diiing doooong* :)
void main_core1(){
    init_doorbell(); //initialize doorbell DOORBELL_NUM_CORE0_TO_CORE1
    init_pio(pio0, 1, sample_pins[0]); //initialize pio for sampling
    //init_pio_dma(pio0, sm);

    for(;;){
        printf("%x\n", test_pio());
        if (core1_cur_buf_full && dma_done){
            if (!doorbell_rang){
                multicore_doorbell_set_other_core(DOORBELL_NUM_CORE1_TO_CORE0);
                doorbell_rang = true;
            }
            if (pending_core1){
                swap_buffers();
            }
        }
        sleep_ms(500);
    }
    for(;;); //just in case :)
} 