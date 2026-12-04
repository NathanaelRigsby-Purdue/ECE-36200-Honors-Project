// scope_ctrl.c
#include "USB_include/USB_queue_linker.h"
#include "pico/util/queue.h"

static queue_t cmd_q;
static volatile acq_state_t state = ACQ_STOPPED;

void scope_ctrl_init(void)                { queue_init(&cmd_q, sizeof(scope_cmd_t), 8); }
bool scope_ctrl_send(scope_cmd_t c)       { return queue_try_add(&cmd_q, &c); }
bool scope_ctrl_poll(scope_cmd_t *c)      { return queue_try_remove(&cmd_q, c); }
void scope_ctrl_set_state(acq_state_t s)  { state = s; }
acq_state_t scope_ctrl_get_state(void)    { return state; }
