#ifndef SCOPE_CTRL_H
#define SCOPE_CTRL_H
#include <stdbool.h>
#include <stddef.h>

typedef enum { CMD_RUN, CMD_STOP, CMD_SINGLE } scope_cmd_t;
typedef enum { ACQ_STOPPED, ACQ_RUNNING, ACQ_ARMED, ACQ_DONE } acq_state_t;
extern volatile bool switch_to_digital;

void        scope_ctrl_init(void);                 // call once, before launching core 1
bool        scope_ctrl_send(scope_cmd_t c);        // core 0: parser -> queue
bool        scope_ctrl_poll(scope_cmd_t *c);       // core 1: queue -> sampler
void        scope_ctrl_set_state(acq_state_t s);   // core 1 ONLY
acq_state_t scope_ctrl_get_state(void);            // anyone
bool scope_get_measurements(float *freq_hz, float *period_s, float *avg_v);
size_t scope_get_waveform(void *dst, size_t max_bytes);
float  scope_get_sample_rate_hz(void);
#endif