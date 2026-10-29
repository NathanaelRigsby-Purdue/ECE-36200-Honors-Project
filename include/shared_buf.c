#include "shared_buf.h"

//declare shared buffers in a separate file and use extern so both cores can find it
volatile uint32_t buf[2][BUF_LEN];