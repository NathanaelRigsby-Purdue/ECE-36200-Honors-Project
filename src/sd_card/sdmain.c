#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "ff.h"
#include "diskio.h"
#include <stdio.h>
#include <string.h>

/*******************************************************************/

#define PIN_SD_MISO 20
#define PIN_SD_CS 17
#define PIN_SD_SCK 18
#define PIN_SD_MOSI 19

/*******************************************************************/

void init_spi_sdcard() {
    //initialize CS pin as an SIO controlled output pin at level high
    gpio_set_dir(PIN_SD_CS, GPIO_OUT);
    gpio_put(PIN_SD_CS, true);
    gpio_set_function(PIN_SD_CS, GPIO_FUNC_SIO);
    
    gpio_set_function(PIN_SD_MISO, GPIO_FUNC_SPI);
    gpio_set_function(PIN_SD_SCK, GPIO_FUNC_SPI);
    gpio_set_function(PIN_SD_MOSI, GPIO_FUNC_SPI);

    spi_init(spi0, 400 * 1000);

    spi_set_format(spi0, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
}

void disable_sdcard() {
    gpio_put(PIN_SD_CS, true); //set CS to high (inactive)
    uint8_t disable = 0xFF;
    spi_write_blocking(spi0, &disable, 1);

    gpio_set_function(PIN_SD_MOSI, GPIO_FUNC_SIO);
    gpio_put(PIN_SD_MOSI, true);
}

void enable_sdcard() {
    gpio_put(PIN_SD_CS, false);
    gpio_set_function(PIN_SD_MOSI, GPIO_FUNC_SPI);
}

void sdcard_io_high_speed() {
    spi_set_baudrate(spi0, 12 * 1000 * 1000);
}

void init_sdcard_io() {
    init_spi_sdcard();
    disable_sdcard();
}

/*******************************************************************/

void init_uart();
void init_uart_irq();
void date(int argc, char *argv[]);
void command_shell();

int sd_main() {
    stdio_init_all();
    //setbuf(stdout, NULL);
    sleep_ms(5000);
    printf("dsad\n");
    printf("dsad\n");

    // Initialize the standard input/output library
    init_uart();
    init_uart_irq();
    
    init_sdcard_io();
    
    // SD card functions will initialize everything.
    command_shell();

    for(;;);
}