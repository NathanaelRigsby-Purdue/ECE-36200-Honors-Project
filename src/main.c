#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"
//#include "hardware/timer.h"
//#include "hardware/irq.h"
//#include "hardware/adc.h"
//#include "hardware/dma.h"
////#include "hardware/xosc.h"
//#include "pico/multicore.h"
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

int main() {
    init_gpio();
    printf("Hello world");
    while (true) {
        printf("%d\r", gpio_get(27));
    }
    return 0;
}