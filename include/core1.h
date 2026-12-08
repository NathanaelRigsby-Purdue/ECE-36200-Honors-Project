#pragma once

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
#include "sample_pins.pio.h"
#include "fast_wave.pio.h"
#include "core0.h"

#define FAST_WAVE_PIN 34

void init_sample_timer();
void digital_main_core1();
void doorbell_isr();
void change_sample_rate();