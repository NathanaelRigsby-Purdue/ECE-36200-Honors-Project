#pragma once

#include "parameters.h"

typedef struct buffer{
    uint32_t arr[BUF_LEN] __attribute__((aligned(4096))); //array of sample data
    int idx_next; //index of the next bit to write to out of the whole 
} sample_buf;

volatile sample_buf buf[2];