// defines the SCPI functions used in acq.c 

// acq_iface.h
// Contract between the USBTMC/SCPI layer (core 0, remote.c) and the acquisition code.
// YOU implement the functions in the "acquisition side" section; the USB layer only calls them.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

// ------------------------------------------------------------------ configuration
// Enum order matters: the SCPI parser maps keyword index -> enum value.
typedef enum { ACQ_MODE_DIGITAL = 0, ACQ_MODE_ANALOG = 1 } acq_mode_t;
typedef enum { TRIG_SRC_IMMEDIATE = 0, TRIG_SRC_DIGITAL = 1, TRIG_SRC_ANALOG = 2 } trig_src_t;
typedef enum { TRIG_TYPE_EDGE = 0, TRIG_TYPE_LEVEL = 1 } trig_type_t;
typedef enum { TRIG_SLOPE_RISING = 0, TRIG_SLOPE_FALLING = 1 } trig_slope_t;
typedef enum { DIG_COND_RISING = 0, DIG_COND_FALLING = 1, DIG_COND_HIGH = 2, DIG_COND_LOW = 3 } dig_cond_t;

typedef struct {
    acq_mode_t   mode;
    double       sample_rate_hz;
    trig_src_t   trig_src;
    trig_type_t  trig_type;
    trig_slope_t trig_slope;     // used with TRIG_TYPE_EDGE
    double       trig_level_v;   // analog trigger level, volts
    dig_cond_t   dig_cond;       // digital trigger condition
    uint32_t     timeout_ms;     // 0 = wait forever
} acq_cfg_t;

// ------------------------------------------------------------------ acquisition status / commands
typedef enum { ACQ_IDLE = 0, ACQ_ARMED, ACQ_RUNNING, ACQ_DONE, ACQ_TIMEOUT } acq_state_t;
typedef enum { ACQ_CMD_NONE = 0, ACQ_CMD_RUN, ACQ_CMD_STOP, ACQ_CMD_SINGLE } acq_cmd_t;

// ------------------------------------------------------------------ captured data
typedef struct {
    const void *data;            // stable until acq_release(); little-endian samples
    size_t      bytes;           // size of data in bytes
    acq_mode_t  mode;
    uint32_t    n_samples;
    double      sample_rate_hz;  // measured, not nominal
    uint32_t    seq;             // increments with every completed capture
} capture_t;

typedef struct {
    bool   valid;
    double freq_hz, period_s, duty;      // digital (and analog if you compute them)
    double vpp, vmax, vmin;              // analog, volts
} meas_t;

// ------------------------------------------------------------------ acquisition side (you implement)
void        acq_default_cfg(acq_cfg_t *c);
// Validate against hardware limits (rate range, mode, trigger combos). Return false if unsupported.
// If valid, publish it so core 1 picks it up at the START of its next capture (never mid-capture).
bool        acq_apply_cfg(const acq_cfg_t *c);
void        acq_request(acq_cmd_t cmd);          // core 1 consumes it at a capture boundary
acq_state_t acq_get_state(void);
// Take the newest COMPLETE capture and mark its buffer READING. Core 1 must never write a
// READING buffer. Returns false if no complete capture exists.
bool        acq_claim_newest(capture_t *out);
void        acq_release(void);                   // buffer goes back to core 1
bool        acq_peek(capture_t *out);            // metadata only, does not claim (data may be NULL)
bool        acq_get_meas(meas_t *m);             // latest automatic measurements

// ------------------------------------------------------------------ USB side (remote.c, core 0)
void remote_init(void);   // call once, after other init
void remote_task(void);   // call every main-loop iteration; never block core 0 for more than a few ms