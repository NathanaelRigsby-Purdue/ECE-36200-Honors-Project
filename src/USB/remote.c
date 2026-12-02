// file where all the USB code happens 
// reads the text commands from the computer, figures out what they mean, and sends answers back
// src/remote.c : USBTMC callbacks + SCPI-style command parser (runs on CORE 0 only).
//
// Ownership rules (see USB_INTERFACE.md):
//   * Everything here executes inside tud_task() on core 0. This file is the ONLY writer of `cfg`.
//   * It never touches acquisition buffers directly. It claims a COMPLETE capture through
//     acq_claim_newest(), which marks that buffer READING so core 1 cannot overwrite it, and
//     releases it when the transfer finishes, is aborted/cleared, or the next command arrives.
//   * Configuration and run/stop requests are handed to the acquisition side through
//     acq_apply_cfg()/acq_request(); core 1 applies them at a capture boundary.
//
// NOTE: callback names/signatures follow current TinyUSB (tud_usbtmc_*; older releases used
// tud_usbtmc_app_*). Diff against the usbtmc example in YOUR framework-picosdk copy
// (lib/tinyusb/examples/device/usbtmc/src/usbtmc_app.c) and rename if the compiler complains.


#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tusb.h"
#include "pico/unique_id.h"
#include "acq_iface.h"
#include "usb_stage.h"

#if USB_STAGE == 2     // this whole file is only built for the USBTMC stage

#define IDN_MAKER   "ECE362"
#define IDN_MODEL   "ScopeLA"
#define FW_VERSION  "0.1"

#define RX_MAX      160
#define STAGE_MAX   4096
#define ERRQ_LEN    8

// ------------------------------------------------------------------ state (core 0 only)
static acq_cfg_t cfg;
static char      serial[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];

static char   rx_buf[RX_MAX + 1];
static size_t rx_len;
static bool   rx_overflow;

static char          head[96];            // text reply, or "#8nnnnnnnn" block header
static size_t        head_len;
static const uint8_t *payload;            // block payload (stable captured buffer) or NULL
static size_t        payload_len;
static size_t        tx_off, tx_total, tx_pending;
static bool          reply_ready, claim_held;
static uint8_t       tx_stage[STAGE_MAX]; // chunk handed to USB; must stay untouched until the transfer completes

static int16_t errq[ERRQ_LEN];
static int     errn;

// ------------------------------------------------------------------ errors
static const char *err_msg(int c) {
    switch (c) {
    case 0:    return "No error";
    case -102: return "Syntax error";
    case -109: return "Missing parameter";
    case -113: return "Undefined header";
    case -200: return "Execution error";
    case -221: return "Settings conflict";
    case -224: return "Illegal parameter value";
    case -230: return "Data corrupt or stale";     // also used for "no capture data available"
    case -350: return "Queue overflow";
    case -365: return "Time out error";
    case -410: return "Query INTERRUPTED";
    case -420: return "Query UNTERMINATED";
    default:   return "Unknown error";
    }
}

static void err_push(int code) {
    if (errn < ERRQ_LEN) errq[errn++] = (int16_t)code;
    else errq[ERRQ_LEN - 1] = -350;
}

// ------------------------------------------------------------------ reply building
static void release_claim(void) {
    if (claim_held) { acq_release(); claim_held = false; }
}

static void drop_reply(void) {
    reply_ready = false;
    tx_off = tx_total = tx_pending = 0;
    release_claim();
}

static void reply_text(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(head, sizeof head - 1, fmt, ap);
    va_end(ap);
    if (n < 0) n = 0;
    if ((size_t)n > sizeof head - 2) n = (int)(sizeof head - 2);
    head[n++] = '\n';
    head_len = (size_t)n;
    payload = NULL;
    payload_len = 0;
    tx_off = 0;
    tx_total = head_len;
    reply_ready = true;
}

// IEEE 488.2 definite-length block: '#' '8' <8 digits> <bytes> '\n'
static void reply_block(const void *p, size_t len) {
    head_len = (size_t)snprintf(head, sizeof head, "#8%08u", (unsigned)len);   // 10 chars
    payload = (const uint8_t *)p;
    payload_len = len;
    tx_off = 0;
    tx_total = head_len + len + 1;
    reply_ready = true;
}

// Copy bytes [off, off+n) of the logical reply stream (head + payload + '\n' for blocks).
static size_t stream_copy(uint8_t *dst, size_t off, size_t n) {
    size_t done = 0;
    while (done < n) {
        size_t pos = off + done, chunk;
        if (pos < head_len) {
            chunk = head_len - pos;
            if (chunk > n - done) chunk = n - done;
            memcpy(dst + done, head + pos, chunk);
        } else if (pos < head_len + payload_len) {
            size_t p = pos - head_len;
            chunk = payload_len - p;
            if (chunk > n - done) chunk = n - done;
            memcpy(dst + done, payload + p, chunk);
        } else {
            dst[done] = '\n';
            chunk = 1;
        }
        done += chunk;
    }
    return done;
}

// ------------------------------------------------------------------ keyword matching (SCPI short/long forms)
// Pattern "CONFigure" matches CONFIGURE, CONF, configure, conf (case-insensitive).
static bool kw_eq(const char *tok, size_t tl, const char *pat, size_t pl) {
    bool ok = (tl == pl);
    for (size_t i = 0; ok && i < pl; i++)
        ok = toupper((unsigned char)tok[i]) == toupper((unsigned char)pat[i]);
    if (ok) return true;
    size_t sl = 0;
    for (size_t i = 0; i < pl; i++) {
        if (islower((unsigned char)pat[i])) continue;
        if (sl >= tl || toupper((unsigned char)tok[sl]) != pat[i]) return false;
        sl++;
    }
    return sl == tl;
}

static bool hdr_match(const char *h, const char *p) {
    if (*h == ':') h++;
    for (;;) {
        const char *he = h; while (*he && *he != ':') he++;
        const char *pe = p; while (*pe && *pe != ':') pe++;
        if (!kw_eq(h, (size_t)(he - h), p, (size_t)(pe - p))) return false;
        if (!*he || !*pe) return !*he && !*pe;
        h = he + 1;
        p = pe + 1;
    }
}

static int pick(const char *a, const char *const *names, int n) {
    size_t al = strlen(a);
    for (int i = 0; i < n; i++)
        if (kw_eq(a, al, names[i], strlen(names[i]))) return i;
    return -1;
}

// ------------------------------------------------------------------ command handlers
static void apply(const acq_cfg_t *t) {
    if (acq_apply_cfg(t)) cfg = *t;
    else err_push(-221);                       // valid syntax, but the hardware cannot do it
}

static bool no_query(bool q) {
    if (q) { err_push(-113); reply_text("ERR"); return true; }
    return false;
}

static void h_idn(char *a, bool q) {
    (void)a;
    if (!q) { err_push(-113); return; }
    reply_text("%s,%s,%s,%s", IDN_MAKER, IDN_MODEL, serial, FW_VERSION);
}
static void h_ver(char *a, bool q) { (void)a; if (!q) { err_push(-113); return; } reply_text("1999.0"); }
static void h_opc(char *a, bool q) { (void)a; if (q) reply_text("1"); }
static void h_cls(char *a, bool q) { (void)a; if (no_query(q)) return; errn = 0; }

static void h_rst(char *a, bool q) {
    (void)a;
    if (no_query(q)) return;
    acq_request(ACQ_CMD_STOP);
    acq_default_cfg(&cfg);
    acq_apply_cfg(&cfg);
    errn = 0;
}

static void h_err(char *a, bool q) {
    (void)a;
    if (!q) { err_push(-113); return; }
    int c = 0;
    if (errn) {
        c = errq[0];
        memmove(errq, errq + 1, (size_t)(errn - 1) * sizeof errq[0]);
        errn--;
    }
    reply_text("%d,\"%s\"", c, err_msg(c));
}

static const char *const mode_n[]  = { "DIGital", "ANALog" };
static const char *const mode_s[]  = { "DIG", "ANAL" };
static const char *const src_n[]   = { "IMMediate", "DIGital", "ANALog" };
static const char *const src_s[]   = { "IMM", "DIG", "ANAL" };
static const char *const type_n[]  = { "EDGE", "LEVel" };
static const char *const type_s[]  = { "EDGE", "LEV" };
static const char *const slope_n[] = { "RISing", "FALLing" };
static const char *const slope_s[] = { "RIS", "FALL" };
static const char *const cond_n[]  = { "RISing", "FALLing", "HIGH", "LOW" };
static const char *const cond_s[]  = { "RIS", "FALL", "HIGH", "LOW" };

#define ENUM_HANDLER(fname, field, names, shorts, count)                  \
    static void fname(char *a, bool q) {                                  \
        if (q) { reply_text("%s", shorts[cfg.field]); return; }           \
        int i = pick(a, names, count);                                    \
        if (i < 0) { err_push(a[0] ? -224 : -109); return; }              \
        acq_cfg_t t = cfg; t.field = i; apply(&t);                        \
    }

ENUM_HANDLER(h_mode,   mode,       mode_n,  mode_s,  2)
ENUM_HANDLER(h_tsrc,   trig_src,   src_n,   src_s,   3)
ENUM_HANDLER(h_ttype,  trig_type,  type_n,  type_s,  2)
ENUM_HANDLER(h_tslope, trig_slope, slope_n, slope_s, 2)
ENUM_HANDLER(h_tdig,   dig_cond,   cond_n,  cond_s,  4)

static bool parse_num(const char *a, double *out) {
    if (!*a) { err_push(-109); return false; }
    char *end;
    double v = strtod(a, &end);
    if (end == a || *end) { err_push(-224); return false; }
    *out = v;
    return true;
}

static void h_rate(char *a, bool q) {
    if (q) { reply_text("%.9g", cfg.sample_rate_hz); return; }
    double v;
    if (!parse_num(a, &v)) return;
    if (!(v > 0)) { err_push(-224); return; }
    acq_cfg_t t = cfg; t.sample_rate_hz = v; apply(&t);
}

static void h_tlevel(char *a, bool q) {
    if (q) { reply_text("%.6g", cfg.trig_level_v); return; }
    double v;
    if (!parse_num(a, &v)) return;
    if (v < 0.0 || v > 3.3) { err_push(-224); return; }
    acq_cfg_t t = cfg; t.trig_level_v = v; apply(&t);
}

static void h_timeout(char *a, bool q) {          // seconds; 0 = wait forever
    if (q) { reply_text("%.3f", cfg.timeout_ms / 1000.0); return; }
    double v;
    if (!parse_num(a, &v)) return;
    if (v < 0.0 || v > 3600.0) { err_push(-224); return; }
    acq_cfg_t t = cfg; t.timeout_ms = (uint32_t)(v * 1000.0 + 0.5); apply(&t);
}

static void h_run(char *a, bool q)    { (void)a; if (no_query(q)) return; acq_request(ACQ_CMD_RUN); }
static void h_stop(char *a, bool q)   { (void)a; if (no_query(q)) return; acq_request(ACQ_CMD_STOP); }
static void h_single(char *a, bool q) { (void)a; if (no_query(q)) return; acq_request(ACQ_CMD_SINGLE); }

static void h_state(char *a, bool q) {
    static const char *const names[] = { "IDLE", "ARMED", "RUNNING", "DONE", "TIMEOUT" };
    static acq_state_t last = ACQ_IDLE;
    (void)a;
    if (!q) { err_push(-113); return; }
    acq_state_t s = acq_get_state();
    if (s == ACQ_TIMEOUT && last != ACQ_TIMEOUT) err_push(-365);   // report a timeout once
    last = s;
    reply_text("%s", names[s]);
}

static void meas_reply(int which) {
    meas_t m;
    if (!acq_get_meas(&m) || !m.valid) { err_push(-230); reply_text("NAN"); return; }
    double v = 0;
    switch (which) {
    case 0: v = m.freq_hz;  break;
    case 1: v = m.period_s; break;
    case 2: v = m.duty;     break;
    case 3: v = m.vpp;      break;
    case 4: v = m.vmax;     break;
    case 5: v = m.vmin;     break;
    }
    reply_text("%.9g", v);
}
#define MEAS_HANDLER(fname, id) \
    static void fname(char *a, bool q) { (void)a; if (!q) { err_push(-113); return; } meas_reply(id); }
MEAS_HANDLER(h_m_freq,   0)
MEAS_HANDLER(h_m_period, 1)
MEAS_HANDLER(h_m_duty,   2)
MEAS_HANDLER(h_m_vpp,    3)
MEAS_HANDLER(h_m_vmax,   4)
MEAS_HANDLER(h_m_vmin,   5)

static void h_info(char *a, bool q) {
    (void)a;
    if (!q) { err_push(-113); return; }
    capture_t c;
    if (!acq_peek(&c)) { err_push(-230); reply_text("NONE,0,0,0,NONE"); return; }
    if (c.mode == ACQ_MODE_DIGITAL)
        reply_text("DIG,%.9g,%u,%u,PACKED32LSB", c.sample_rate_hz, (unsigned)c.n_samples, (unsigned)c.seq);
    else
        reply_text("ANAL,%.9g,%u,%u,U16LE12", c.sample_rate_hz, (unsigned)c.n_samples, (unsigned)c.seq);
}

static void data_reply(acq_mode_t want) {
    capture_t c;
    release_claim();
    if (!acq_claim_newest(&c)) {
        err_push(-230);
        reply_block(NULL, 0);                     // defined "no data" response: empty block "#800000000"
        return;
    }
    claim_held = true;
    if (c.mode != want) {
        release_claim();
        err_push(-230);
        reply_block(NULL, 0);
        return;
    }
    reply_block(c.data, c.bytes);
}
static void h_data_dig(char *a, bool q) { (void)a; if (!q) { err_push(-113); return; } data_reply(ACQ_MODE_DIGITAL); }
static void h_data_ana(char *a, bool q) { (void)a; if (!q) { err_push(-113); return; } data_reply(ACQ_MODE_ANALOG); }

typedef struct { const char *pat; void (*fn)(char *args, bool q); } cmd_t;
static const cmd_t cmds[] = {
    { "*IDN",                     h_idn },
    { "*RST",                     h_rst },
    { "*CLS",                     h_cls },
    { "*OPC",                     h_opc },
    { "SYSTem:ERRor",             h_err },
    { "SYSTem:VERSion",           h_ver },
    { "CONFigure:MODE",           h_mode },
    { "CONFigure:RATE",           h_rate },
    { "TRIGger:SOURce",           h_tsrc },
    { "TRIGger:TYPE",             h_ttype },
    { "TRIGger:SLOPe",            h_tslope },
    { "TRIGger:LEVel",            h_tlevel },
    { "TRIGger:DIGital:CONDition", h_tdig },
    { "ACQuire:TIMEout",          h_timeout },
    { "ACQuire:RUN",              h_run },
    { "ACQuire:STOP",             h_stop },
    { "ACQuire:SINGle",           h_single },
    { "ACQuire:STATe",            h_state },
    { "MEASure:FREQuency",        h_m_freq },
    { "MEASure:PERiod",           h_m_period },
    { "MEASure:DUTY",             h_m_duty },
    { "MEASure:VPP",              h_m_vpp },
    { "MEASure:VMAX",             h_m_vmax },
    { "MEASure:VMIN",             h_m_vmin },
    { "DATA:INFO",                h_info },
    { "DATA:DIGital",             h_data_dig },
    { "DATA:ANALog",              h_data_ana },
};

static void run_one(char *cmd) {
    while (isspace((unsigned char)*cmd)) cmd++;
    if (!*cmd) return;
    char *args = cmd;
    while (*args && !isspace((unsigned char)*args)) args++;
    if (*args) { *args++ = 0; while (isspace((unsigned char)*args)) args++; }

    size_t hl = strlen(cmd);
    bool q = hl && cmd[hl - 1] == '?';
    if (q) cmd[hl - 1] = 0;
    size_t al = strlen(args);
    while (al && isspace((unsigned char)args[al - 1])) args[--al] = 0;

    if (q && reply_ready) { err_push(-410); drop_reply(); }   // a second query replaces the first

    for (size_t i = 0; i < sizeof cmds / sizeof cmds[0]; i++) {
        if (hdr_match(cmd, cmds[i].pat)) { cmds[i].fn(args, q); return; }
    }
    err_push(-113);                                           // unsupported command
    if (q) reply_text("ERR");                                 // so the host's read never times out
}

static void process_message(void) {
    while (rx_len && (rx_buf[rx_len - 1] == '\n' || rx_buf[rx_len - 1] == '\r')) rx_len--;
    rx_buf[rx_len] = 0;
    if (rx_overflow) { err_push(-102); reply_text("ERR"); return; }
    char *save;
    for (char *c = strtok_r(rx_buf, ";", &save); c; c = strtok_r(NULL, ";", &save)) run_one(c);
}

// ------------------------------------------------------------------ public init/task
void remote_init(void) {
    pico_get_unique_board_id_string(serial, sizeof serial);
    acq_default_cfg(&cfg);
    acq_apply_cfg(&cfg);
    tusb_init();
}

void remote_task(void) {
    tud_task();
}

// ------------------------------------------------------------------ USBTMC class callbacks
static usbtmc_response_capabilities_t const capabilities = {
    .USBTMC_status = USBTMC_STATUS_SUCCESS,
    //.USBTMC_version = USBTMC_VERSION,
    .bmIntfcCapabilities = { .listenOnly = 0, .talkOnly = 0, .supportsIndicatorPulse = 0 },
    .bmDevCapabilities   = { .canEndBulkInOnTermChar = 0 },
};

usbtmc_response_capabilities_t const *tud_usbtmc_get_capabilities_cb(void) {
    return &capabilities;
}

void tud_usbtmc_open_cb(uint8_t interface_id) {
    (void)interface_id;
    drop_reply();
    tud_usbtmc_start_bus_read();
}

bool tud_usbtmc_msgBulkOut_start_cb(usbtmc_msg_request_dev_dep_out const *msgHeader) {
    (void)msgHeader;
    drop_reply();              // a new command abandons any unread reply and releases its buffer
    rx_len = 0;
    rx_overflow = false;
    return true;
}

bool tud_usbtmc_msg_data_cb(void *data, size_t len, bool transfer_complete) {
    if (rx_len + len > RX_MAX) { rx_overflow = true; len = RX_MAX - rx_len; }
    memcpy(rx_buf + rx_len, data, len);
    rx_len += len;
    if (transfer_complete) process_message();
    tud_usbtmc_start_bus_read();
    return true;
}

bool tud_usbtmc_msgBulkIn_request_cb(usbtmc_msg_request_dev_dep_in const *request) {
    if (!reply_ready) {
        err_push(-420);                                       // read with nothing to send: answer, don't hang
        tx_stage[0] = '\n';
        tx_pending = 0;
        return tud_usbtmc_transmit_dev_msg_data(tx_stage, 1, true, false);
    }
    size_t want = request->TransferSize;
    if (want > STAGE_MAX) want = STAGE_MAX;
    size_t left = tx_total - tx_off;
    size_t n = want < left ? want : left;
    stream_copy(tx_stage, tx_off, n);
    tx_pending = n;
    return tud_usbtmc_transmit_dev_msg_data(tx_stage, n, tx_off + n == tx_total, false);
}

bool tud_usbtmc_msgBulkIn_complete_cb(void) {
    if (reply_ready) {
        tx_off += tx_pending;
        tx_pending = 0;
        if (tx_off >= tx_total) drop_reply();                 // whole reply delivered: release the capture
    }
    tud_usbtmc_start_bus_read();
    return true;
}

// ---- clear / abort handling: always release any claimed capture so acquisition is never blocked
bool tud_usbtmc_initiate_clear_cb(uint8_t *tmcResult) {
    *tmcResult = USBTMC_STATUS_SUCCESS;
    drop_reply();
    rx_len = 0;
    return true;
}
bool tud_usbtmc_check_clear_cb(usbtmc_get_clear_status_rsp_t *rsp) {
    drop_reply();
    rsp->USBTMC_status = USBTMC_STATUS_SUCCESS;
    rsp->bmClear.BulkInFifoBytes = 0u;
    return true;
}
bool tud_usbtmc_initiate_abort_bulk_in_cb(uint8_t *tmcResult) {
    *tmcResult = USBTMC_STATUS_SUCCESS;
    drop_reply();
    return true;
}
bool tud_usbtmc_check_abort_bulk_in_cb(usbtmc_check_abort_bulk_rsp_t *rsp) {
    (void)rsp;
    drop_reply();
    tud_usbtmc_start_bus_read();
    return true;
}
bool tud_usbtmc_initiate_abort_bulk_out_cb(uint8_t *tmcResult) {
    *tmcResult = USBTMC_STATUS_SUCCESS;
    return true;
}
bool tud_usbtmc_check_abort_bulk_out_cb(usbtmc_check_abort_bulk_rsp_t *rsp) {
    (void)rsp;
    tud_usbtmc_start_bus_read();
    return true;
}
void tud_usbtmc_bulkIn_clearFeature_cb(void) { drop_reply(); }
void tud_usbtmc_bulkOut_clearFeature_cb(void) { tud_usbtmc_start_bus_read(); }

#endif /* USB_STAGE == 2 */