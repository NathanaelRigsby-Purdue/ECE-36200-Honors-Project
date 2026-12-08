#include "core1.h"

/*
* CORE 1 FUNCTIONS
* Write to a buffer
* Change flags
* Message other core using doorbells
*/

volatile uint core1_cur_buf = 0; //current buffer core 1 will write to
volatile bool pending_core1 = false;       
volatile bool core1_cur_buf_full = false; 
static volatile bool dma_done = false;
static bool doorbell_rang = false;      
static PIO g_pio = pio0; //get it? g_pio like gpio ha ha ha i'm so funny
static uint sm = 0;  
uint dma_chan[2];  
//SampleRates cur_sample_rate = SAMPLE_RATE_FAST; //cur_sample_rate starts at 10MHz
bool swap_sample_rate = true;
static bool is_digital_core1_setup = false;
static uint pio_offset = 0;
SampleRates cur_sample_rate = SAMPLE_RATE_FAST; //cur_sample_rate starts at 10MHz

//initialize doorbell DOORBELL_NUM_CORE0_TO_CORE1
static void init_doorbell(){
    multicore_doorbell_clear_current_core(DOORBELL_NUM_CORE0_TO_CORE1); //clear in case there were any left over doorbells
    irq_set_exclusive_handler(SIO_IRQ_BELL, doorbell_isr);
    irq_set_enabled(SIO_IRQ_BELL, true);
}

static void dma_buffer_filled_isr(){
    uint cur_chan = dma_chan[core1_cur_buf];

    if (dma_hw -> ints1 & (1u << cur_chan)){
        dma_hw -> ints1 = (1u << cur_chan);
        dma_done = true;
        core1_cur_buf_full = true;
    }
}

void init_pio(PIO pio, uint state_machine, uint base_pin){
    g_pio = pio;
    sm = state_machine;

    pio_set_gpio_base(g_pio, 16);
    for(int i = 0; i < NUM_SAMPLE_PINS; i++){
        pio_gpio_init(pio, base_pin + i);
    }
    pio_sm_set_consecutive_pindirs(pio, sm, base_pin, NUM_SAMPLE_PINS, false);

    //load program
    pio_offset = pio_add_program(pio, &sample_pins_program);

    //configuration settings for the pio program
    pio_sm_config config = sample_pins_program_get_default_config(pio_offset);
    sm_config_set_in_pins(&config, base_pin);

    //configure input shifter to get 32 bits
    sm_config_set_in_shift(&config, false, true, 32);

    //set clock division for sample frequency (VERY IMPORTANT PART)
    float clock_div = (float) clock_get_hz(clk_sys) / cur_sample_rate;
    sm_config_set_clkdiv(&config, clock_div);
     
    pio_sm_init(pio, sm, pio_offset, &config);
    pio_sm_set_enabled(pio, sm, true);
}

void init_pio_dma(PIO pio, uint sm){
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
        //channel_config_set_ring(&config, true, DMA_RING_SIZE);
        channel_config_set_chain_to(&config, dma_chan[i]);

        dma_channel_configure(dma_chan[i], &config, buf[i].arr, &pio -> rxf[sm], DMA_WORD_COUNT, false);
        dma_channel_set_irq1_enabled(dma_chan[i], true);
    }

    irq_set_exclusive_handler(DMA_IRQ_1, dma_buffer_filled_isr);
    irq_set_enabled(DMA_IRQ_1, true);

    core1_cur_buf = 0;
    dma_done = false;
    core1_cur_buf_full = false;
    dma_channel_set_write_addr(dma_chan[0], buf[0].arr, false);
    dma_channel_set_trans_count(dma_chan[0], DMA_WORD_COUNT, false);
    dma_channel_start(dma_chan[0]); //trigger first one
}

void swap_buffers(){
    uint old_channel = dma_chan[core1_cur_buf];
    uint new_buf = core1_cur_buf ^ 1u;
    uint new_channel = dma_chan[new_buf];

    while (dma_channel_is_busy(old_channel)) tight_loop_contents();
    dma_hw -> ints1 = (1u << old_channel); //clear any old interrupts

    //get the old channel ready to write again
    dma_channel_set_write_addr(old_channel, buf[core1_cur_buf].arr, false);
    dma_channel_set_trans_count(old_channel, DMA_WORD_COUNT, false);

    //switch flags
    core1_cur_buf = new_buf;
    buf[core1_cur_buf].idx_next = 0;
    core1_cur_buf_full = false;
    dma_done = false;
    doorbell_rang = false;
    pending_core1 = false;
    swap_sample_rate = false;

    pio_sm_clear_fifos(g_pio, sm); //clear old words in the fifo

    
    if (swap_sample_rate) {
        cur_sample_rate = (cur_sample_rate == SAMPLE_RATE_FAST) ? SAMPLE_RATE_SLOW : SAMPLE_RATE_FAST;
        float clk_div = (float) clock_get_hz(clk_sys) / (float) cur_sample_rate;
        pio_sm_set_clkdiv(g_pio, sm, clk_div);
    }
    
    //enable new dma
    dma_channel_set_write_addr(new_channel, buf[core1_cur_buf].arr, false);
    dma_channel_set_trans_count(new_channel, DMA_WORD_COUNT, false);
    dma_channel_start(new_channel);

    //sio_hw -> gpio_togl = (1u << 25); //toggle the blue light as an indicator of the buffer swapping
}

void change_sample_rate(){
    swap_sample_rate = true;
}

void init_fast_wave(PIO pio, int sm){
    pio_set_gpio_base(pio, 16);
    pio_gpio_init(pio, FAST_WAVE_PIN);
    pio_sm_set_consecutive_pindirs(pio, sm, FAST_WAVE_PIN, 1, true);

    //load program
    uint off = pio_add_program(pio, &fast_wave_program);

    //configuration settings for the pio program
    pio_sm_config config = fast_wave_program_get_default_config(off);
    sm_config_set_set_pins(&config, FAST_WAVE_PIN, 1);

    //set clock division for sample frequency (VERY IMPORTANT PART)
    float clk_div = 1.0f;
    sm_config_set_clkdiv(&config, clk_div);
    pio_sm_init(pio, sm, off, &config);
    pio_sm_set_enabled(pio, sm, true);
}

//core 1's main function used for taking samples and ringing doorbells *diiing doooong* :)
void digital_main_core1() {
    core1_cur_buf = 0;
    pending_core1 = false;
    core1_cur_buf_full = false;
    dma_done = false;
    doorbell_rang = false;

    init_doorbell(); //initialize doorbell DOORBELL_NUM_CORE0_TO_CORE1
    init_pio(pio0, pio_claim_unused_sm(pio0, true), sample_pins[0]); //initialize pio for sampling
    init_pio_dma(g_pio, sm);

    init_fast_wave(pio2, pio_claim_unused_sm(pio2, true));
    //buffer swap indicator light
    // gpio_init(25);
    // gpio_set_dir(25, true);

    while (!core1_stop_req) {
        if (core1_cur_buf_full && dma_done){
            if (!doorbell_rang){
                pending_core1 = false; //ack from core0 must come after ringing this doorbell
                multicore_doorbell_set_other_core(DOORBELL_NUM_CORE1_TO_CORE0);
                doorbell_rang = true;
            }
            if (pending_core1){
                swap_buffers();
            }
        }
    }

    // 4. CLEANUP: Disable IRQs, abort DMAs, unclaim resources
    irq_set_enabled(DMA_IRQ_1, false);
    irq_remove_handler(DMA_IRQ_1, dma_buffer_filled_isr);

    irq_set_enabled(SIO_IRQ_BELL, false);
    irq_remove_handler(SIO_IRQ_BELL, doorbell_isr);

    pio_sm_set_enabled(g_pio, sm, false);
    pio_sm_clear_fifos(g_pio, sm);
    pio_remove_program(g_pio, &sample_pins_program, pio_offset);
    pio_sm_unclaim(g_pio, sm);

    for (int i = 0; i < 2; i++) {
        dma_channel_set_irq1_enabled(dma_chan[i], false);
        dma_channel_abort(dma_chan[i]);
        dma_hw->ints1 = (1u << dma_chan[i]); // Clear any pending IRQ flags
        dma_channel_unclaim(dma_chan[i]);
    }

    // 5. Tell Core 0 we are ready to be hardware-reset
    core1_has_stopped = true;
    while (true) {
        tight_loop_contents();
    }
}

/*void digital_main_core1_shutdown() {
    core1_cur_buf_full = false;
    dma_done = false;
}*/