#include "pico/stdlib.h"
#include "tusb.h"
#include "usbtmc_app.h"

int main(void) {
    stdio_uart_init();
    printf("boot\n");
    tusb_init();
    while (1) {
        tud_task();
        usbtmc_app_task_iter();
    }
}