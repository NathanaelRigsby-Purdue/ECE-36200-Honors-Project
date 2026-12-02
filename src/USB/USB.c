// main usb code, infinite loop that calls functions in remote.c 

#include <stdio.h>
#include <stdbool.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "tusb.h"
#include "acq_iface.h"

int main() {
    stdio_init_all();
    printf("boot\n");
    remote_init();
    printf("tusb_init done\n");
    uint32_t t = 0;
    while (true) {
        remote_task();
        if (time_us_32() - t > 1000000) {
            t = time_us_32();
            printf("connected=%d mounted=%d\n", tud_connected(), tud_mounted());
        }
    }
}