// core0 code that runs actual logic 
// src/acq.c : PLACEHOLDER acquisition layer so the USB side can be tested before real sampling exists.
//
// Everything here runs on core 0 and fakes a capture instantly:
//   * digital capture = clean square wave, 100 samples per period (50 high, 50 low)
//   * analog capture  = sine wave, 200 samples per period, 1.61 Vpp centred at 1.65 V
// Measurements are the known values of those fake waves, so you can check that
// MEAS:FREQ? == sample_rate / 100 (digital) or sample_rate / 200 (analog).
//
// Handy test hooks:
//   * Set TRIG:SOUR to DIG or ANAL with ACQ:TIME > 0 -> state goes to TIMEOUT (tests error -365).
//   * Set TRIG:SOUR to DIG or ANAL with ACQ:TIME 0     -> state stays ARMED forever.
//   * CONF:RATE above 1e6 in digital mode, or above 5e5 in analog mode -> error -221.
//   * DATA:DIG? before any capture                      -> empty block + error -230.
//
// REPLACING IT LATER (see the comment above each function): keep the function names and
// behaviour, swap the fake internals for your real buffers, core 1 loop and calc functions.


#include <math.h>
#include <string.h>
#include "acq_iface.h"

#define DIG_WORDS   2500          // 2500 words x 32 = 80,000 samples (10,000 bytes)
#define ANA_SAMPLES 4096          // placeholder size; your real one is 40,000

static uint32_t dig_buf[DIG_WORDS];
static uint16_t ana_buf[ANA_SAMPLES];

static acq_cfg_t   cfg;
static acq_state_t state = ACQ_IDLE;
static bool        have_capture;
static bool        claimed;
static capture_t   latest;        // describes the newest capture
static meas_t      latest_meas;
static uint32_t    seq;

// ------------------------------------------------------------------ fake capture generation
static void make_capture(void) {
    // REAL VERSION: core 1 fills a buffer and publishes it as READY; nothing is generated here.
    if (claimed) return;                                   // never touch a buffer that is being read

    if (cfg.mode == ACQ_MODE_DIGITAL) {
        for (uint32_t w = 0; w < DIG_WORDS; w++) {
            uint32_t x = 0;
            for (int b = 0; b < 32; b++) {
                uint32_t n = w * 32u + (uint32_t)b;
                if ((n % 100u) < 50u) x |= 1u << b;        // earliest sample in bit 0, like the real packer
            }
            dig_buf[w] = x;
        }
        latest.data = dig_buf;
        latest.bytes = sizeof dig_buf;
        latest.mode = ACQ_MODE_DIGITAL;
        latest.n_samples = DIG_WORDS * 32u;
        latest.sample_rate_hz = cfg.sample_rate_hz;
        latest_meas = (meas_t){ .valid = true,
                                .freq_hz = cfg.sample_rate_hz / 100.0,
                                .period_s = 100.0 / cfg.sample_rate_hz,
                                .duty = 0.5, .vpp = 0, .vmax = 0, .vmin = 0 };
    } else {
        for (uint32_t n = 0; n < ANA_SAMPLES; n++) {
            float v = 2048.0f + 1000.0f * sinf(6.2831853f * (float)n / 200.0f);
            ana_buf[n] = (uint16_t)v;
        }
        latest.data = ana_buf;
        latest.bytes = sizeof ana_buf;
        latest.mode = ACQ_MODE_ANALOG;
        latest.n_samples = ANA_SAMPLES;
        latest.sample_rate_hz = cfg.sample_rate_hz;
        latest_meas = (meas_t){ .valid = true,
                                .freq_hz = cfg.sample_rate_hz / 200.0,
                                .period_s = 200.0 / cfg.sample_rate_hz,
                                .duty = 0.5,
                                .vpp  = 2000.0 * 3.3 / 4096.0,
                                .vmax = 3048.0 * 3.3 / 4096.0,
                                .vmin = 1048.0 * 3.3 / 4096.0 };
    }
    latest.seq = ++seq;
    have_capture = true;
}

// ------------------------------------------------------------------ interface implementation
void acq_default_cfg(acq_cfg_t *c) {
    // REAL VERSION: same idea, pick defaults your hardware definitely supports.
    c->mode = ACQ_MODE_DIGITAL;
    c->sample_rate_hz = 100000.0;
    c->trig_src = TRIG_SRC_IMMEDIATE;
    c->trig_type = TRIG_TYPE_EDGE;
    c->trig_slope = TRIG_SLOPE_RISING;
    c->trig_level_v = 1.65;
    c->dig_cond = DIG_COND_RISING;
    c->timeout_ms = 0;
}

bool acq_apply_cfg(const acq_cfg_t *c) {
    // REAL VERSION: reject what the hardware cannot do (return false), otherwise store the config
    // where core 1 can read it, and let core 1 copy it at the START of its next capture.
    // Compute the sample interval / ADC clock divider from sample_rate_hz there.
    if (c->mode == ACQ_MODE_DIGITAL && c->sample_rate_hz > 1000000.0) return false;
    if (c->mode == ACQ_MODE_ANALOG  && c->sample_rate_hz > 500000.0)  return false;
    cfg = *c;
    return true;
}

void acq_request(acq_cmd_t cmd) {
    // REAL VERSION: store cmd in a volatile variable; core 1 reads it at a capture boundary and
    // moves between ARMED / RUNNING / DONE / IDLE itself.
    switch (cmd) {
    case ACQ_CMD_STOP:
        state = ACQ_IDLE;
        break;
    case ACQ_CMD_RUN:
    case ACQ_CMD_SINGLE:
        if (cfg.trig_src != TRIG_SRC_IMMEDIATE) {
            // fake "trigger never arrives": timeout if a limit is set, otherwise wait forever
            state = (cfg.timeout_ms > 0) ? ACQ_TIMEOUT : ACQ_ARMED;
        } else {
            make_capture();
            state = (cmd == ACQ_CMD_RUN) ? ACQ_RUNNING : ACQ_DONE;
        }
        break;
    default:
        break;
    }
}

acq_state_t acq_get_state(void) {
    // REAL VERSION: return the state variable that core 1 maintains (make it volatile).
    return state;
}

bool acq_claim_newest(capture_t *out) {
    // REAL VERSION: under a spin lock, pick the newest READY buffer, mark it READING, fill *out.
    // Core 1 must never write a READING buffer.
    if (!have_capture) return false;
    *out = latest;
    claimed = true;
    return true;
}

void acq_release(void) {
    // REAL VERSION: mark the READING buffer FREE again (under the same lock).
    claimed = false;
}

bool acq_peek(capture_t *out) {
    // REAL VERSION: same metadata as claim, but do not change any buffer state.
    if (!have_capture) return false;
    *out = latest;
    return true;
}

bool acq_get_meas(meas_t *m) {
    // REAL VERSION: run your calc functions (calc_digital_period2, analog max/min/p2p) on the newest
    // complete buffer, or return values cached by core 0's main loop. Do NOT do heavy work
    // here: this is called while USB is being serviced.
    if (!have_capture) return false;
    *m = latest_meas;
    return true;
}