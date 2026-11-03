#include "shared_buf.h"

//declare shared buffers in a separate file and use extern so both cores can find it
volatile sample_buf buf[2] = {
    {.idx_next = 0, .arr = {0}},
    {.idx_next = 0, .arr = {0}},
};