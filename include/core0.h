#pragma once

//ONLY INCLUDE WHAT WE NEED
#include <stdio.h>
#include <stdbool.h>
#include "pico/stdlib.h"
#include "hardware/timer.h"
#include "hardware/irq.h"
#include "pico/multicore.h"
#include "parameters.h"
#include "shared_buf.h" //this is where the shared buffers are defined
#include "core1.h" // links core1.c to core0.c
#include "process_funcs.h"
#include "peripherals.h"
#include <math.h>
#include "time.h"
#include "sdcard.h"
#include "queue.h"

//analog includes 
#include "hardware/adc.h"
#include "hardware/dma.h"
#include "analog.h"
#include "arm_math.h"
#include "tusb.h"
#include "usbtmc_app.h"
#include "USB_queue_linker.h"

typedef struct {
    float freq_hz;
    float period_s;
    float avg_v;
    bool valid;
} Meas;

extern volatile bool core1_stop_req;
extern volatile bool core1_has_stopped;