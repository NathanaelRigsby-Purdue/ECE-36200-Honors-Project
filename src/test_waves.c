#include "test_waves.h"

// test wave functions 
void change_input(){
    timer0_hw->intr = (1u << TIMER_INTR_ALARM_2_LSB);
    gpio_xor_mask64(1ull << PWM_TEST_PIN);
    hardware_alarm_set_target(2, timer0_hw->timerawl + INPUT_TIME_US);
}

void init_input_timer(){
    // enable ALARM2 in TIMER0
    hw_set_bits(&timer0_hw->inte, 1u << TIMER_INTE_ALARM_2_LSB);

    // set up the sample_pin_irq handler
    irq_set_exclusive_handler(TIMER0_IRQ_2, change_input);

    // enable TIMER0's IRQ 1
    irq_set_enabled(TIMER0_IRQ_2, true);

    // initialize TIMER0 to fire ALARM2 after input time
    hardware_alarm_set_target(2, timer0_hw->timerawl + INPUT_TIME_US);
}

void init_input_gpio(){
    gpio_init(PWM_TEST_PIN);
    gpio_set_dir(PWM_TEST_PIN, GPIO_OUT);
}