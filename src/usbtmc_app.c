/*
 * usbtmc_app.c -- USBTMC callbacks + minimal SCPI parser.
 * Based on the TinyUSB usbtmc example (MIT license, Nathan Conrad 2019),
 * restructured for the ECE 362 project.
 *
 * OWNERSHIP MODEL (document this in your design doc):
 *   - Everything in this file runs on core 0, in the main loop context:
 *       tud_task()  -> USBTMC callbacks (only COPY bytes / set flags)
 *       usbtmc_app_task_iter() -> parse + execute commands, build response
 *   - Callbacks never parse or touch acquisition state.
 *   - When you add acquisition commands, the parser should push a message into
 *     a small queue / set request flags that core 1 (or the PIO+DMA owner)
 *     consumes. It must never write the live capture buffer directly.
 *   - Waveform transfers should copy from a COMPLETED capture buffer.
 *
 * ERROR / RESPONSE POLICY:
 *   - Every error is pushed to the SCPI error queue, readable with SYSTem:ERRor?
 *   - Unknown *queries* also return the error text immediately, so the host
 *     gets a defined reply instead of a VISA timeout:  -113,"Undefined header"
 *   - Unknown non-query commands produce no response (only a queue entry).
 */

#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <ctype.h>
#include "pico/stdlib.h"
#include "pico/unique_id.h"
#include "tusb.h"
#include "usbtmc_app.h"

//--------------------------------------------------------------------+
// USBTMC capabilities
//--------------------------------------------------------------------+
#if (CFG_TUD_USBTMC_ENABLE_488)
static usbtmc_response_capabilities_488_t const
#else
static usbtmc_response_capabilities_t const
#endif
tud_usbtmc_app_capabilities =
{
    .USBTMC_status = USBTMC_STATUS_SUCCESS,
    .bcdUSBTMC = USBTMC_VERSION,
    .bmIntfcCapabilities =
    {
        .listenOnly = 0,
        .talkOnly = 0,
        .supportsIndicatorPulse = 1
    },
    .bmDevCapabilities = {
        .canEndBulkInOnTermChar = 0
    },

#if (CFG_TUD_USBTMC_ENABLE_488)
    .bcdUSB488 = USBTMC_488_VERSION,
    .bmIntfcCapabilities488 =
    {
        .supportsTrigger = 1,
        .supportsREN_GTL_LLO = 0,
        .is488_2 = 1
    },
    .bmDevCapabilities488 =
    {
      .SCPI = 1,
      .SR1 = 0,
      .RL1 = 0,
      .DT1 = 0,
    }
#endif
};

#define IEEE4882_STB_MAV   (0x10u)   // message available
#define IEEE4882_STB_SRQ   (0x40u)

//--------------------------------------------------------------------+
// Buffers and state  (all accessed from core 0 only)
//--------------------------------------------------------------------+
#define RX_BUF_SZ   256u            // max command message length
#define TX_BUF_SZ   512u            // max response length (grow for waveform later)

static uint8_t  rx_buf[RX_BUF_SZ];
static size_t   rx_len;
static volatile bool cmd_pending;   // complete command waiting for the main loop

static char     tx_buf[TX_BUF_SZ];
static size_t   tx_len;             // total response bytes
static size_t   tx_ix;              // bytes already sent
static volatile bool resp_ready;    // response built, waiting to go out

static volatile bool     bulkin_requested;  // host asked for data before we had it
static volatile uint32_t msg_req_len;       // size of host's IN request
static volatile uint8_t  stb;               // IEEE 488.2 status byte

//--------------------------------------------------------------------+
// SCPI error queue
//--------------------------------------------------------------------+
#define ERRQ_LEN 8
typedef struct { int16_t code; const char *msg; } scpi_err_t;
static scpi_err_t errq[ERRQ_LEN];
static uint8_t err_head, err_count;

static void push_error(int16_t code, const char *msg)
{
  if (err_count >= ERRQ_LEN) {
    errq[(err_head + ERRQ_LEN - 1) % ERRQ_LEN] = (scpi_err_t){ -350, "Queue overflow" };
    return;
  }
  errq[(err_head + err_count) % ERRQ_LEN] = (scpi_err_t){ code, msg };
  err_count++;
}

static scpi_err_t pop_error(void)
{
  if (err_count == 0) return (scpi_err_t){ 0, "No error" };
  scpi_err_t e = errq[err_head];
  err_head = (err_head + 1) % ERRQ_LEN;
  err_count--;
  return e;
}

//--------------------------------------------------------------------+
// SCPI header matching: pattern "SYSTem:ERRor?" matches
// SYST:ERR?, SYSTEM:ERROR?, syst:error?  (case-insensitive, short or long form)
//--------------------------------------------------------------------+
static bool mnem_match(const char *c, size_t cl, const char *p, size_t pl)
{
  char longf[24], shortf[24];
  size_t ll = 0, sl = 0;

  for (size_t i = 0; i < pl && ll < sizeof(longf) - 1; i++) {
    char ch = p[i];
    if (islower((unsigned char)ch)) {
      longf[ll++] = (char)toupper((unsigned char)ch);   // optional letters
    } else {
      longf[ll++] = ch;
      shortf[sl++] = ch;
    }
  }
  longf[ll] = 0;
  shortf[sl] = 0;

  char up[24];
  if (cl >= sizeof(up)) return false;
  for (size_t i = 0; i < cl; i++) up[i] = (char)toupper((unsigned char)c[i]);
  up[cl] = 0;

  return (strcmp(up, longf) == 0) || (strcmp(up, shortf) == 0);
}

static bool match(const char *cmd, const char *pat)
{
  if (*cmd == ':') cmd++;
  for (;;) {
    const char *ce = strchr(cmd, ':');
    const char *pe = strchr(pat, ':');
    size_t cl = ce ? (size_t)(ce - cmd) : strlen(cmd);
    size_t pl = pe ? (size_t)(pe - pat) : strlen(pat);
    if (!mnem_match(cmd, cl, pat, pl)) return false;
    if (!ce || !pe) return (!ce && !pe);
    cmd = ce + 1;
    pat = pe + 1;
  }
}

//--------------------------------------------------------------------+
// Command execution (runs in usbtmc_app_task_iter, NOT in USB callbacks)
//--------------------------------------------------------------------+
static void tx_append(const char *s)
{
  size_t n = strlen(s);
  if (tx_len + n + 2 > TX_BUF_SZ) {          // leave room for ';' and '\n'
    push_error(-225, "Out of memory");
    return;
  }
  memcpy(&tx_buf[tx_len], s, n);
  tx_len += n;
}

// Execute one command. Writes any response text into 'resp' and returns true
// if there is a response.
static bool exec_command(char *hdr, char *args, char *resp, size_t resp_sz)
{
  (void)args;   // used once you add commands with parameters
  bool is_query = (hdr[strlen(hdr) - 1] == '?');

  if (match(hdr, "*IDN?")) {
    char id[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
    pico_get_unique_board_id_string(id, sizeof(id));
    snprintf(resp, resp_sz, "ECE362,ProtonScope,%s,0.1", id);
    return true;
  }
  if (match(hdr, "*RST")) {
    // TODO: reset acquisition settings to defaults (via command queue to core 1)
    return false;
  }
  if (match(hdr, "*CLS")) {
    err_count = 0;
    err_head = 0;
    return false;
  }
  if (match(hdr, "*OPC?")) {
    snprintf(resp, resp_sz, "1");
    return true;
  }
  if (match(hdr, "*OPC")) {
    return false;
  }
  if (match(hdr, "SYSTem:ERRor?")) {
    scpi_err_t e = pop_error();
    snprintf(resp, resp_sz, "%d,\"%s\"", (int)e.code, e.msg);
    return true;
  }

  // ----- ADD YOUR COMMANDS HERE -----
  // e.g. MODE, RATE, TRIGger:SOURce, TRIGger:LEVel, RUN, STOP, SINGle,
  //      ACQuire:STATe?, MEASure:..., WAVeform:DATA? ...
  // -----------------------------------

  push_error(-113, "Undefined header");
  if (is_query) {
    snprintf(resp, resp_sz, "-113,\"Undefined header\"");
    return true;
  }
  return false;
}

static void process_command(void)
{
  // New command while an unread response exists: SCPI "query interrupted"
  if (resp_ready) {
    push_error(-410, "Query INTERRUPTED");
  }
  resp_ready = false;
  tx_len = 0;
  tx_ix  = 0;
  stb   &= (uint8_t)~IEEE4882_STB_MAV;

  rx_buf[rx_len] = 0;                       // rx_len < RX_BUF_SZ is guaranteed
  char *msg = (char *)rx_buf;

  // strip trailing CR / LF / spaces
  size_t n = strlen(msg);
  while (n > 0 && (msg[n - 1] == '\n' || msg[n - 1] == '\r' || msg[n - 1] == ' ')) msg[--n] = 0;

  // split on ';' and run each command
  char *save = msg;
  while (save) {
    char *seg = save;
    char *semi = strchr(seg, ';');
    if (semi) { *semi = 0; save = semi + 1; } else { save = NULL; }

    while (*seg == ' ') seg++;              // trim leading spaces
    if (*seg == 0) continue;

    char *args = strchr(seg, ' ');          // header ends at first space
    if (args) { *args++ = 0; while (*args == ' ') args++; } else { args = seg + strlen(seg); }

    char resp[128];
    resp[0] = 0;
    if (exec_command(seg, args, resp, sizeof(resp))) {
      if (tx_len > 0) tx_append(";");
      tx_append(resp);
    }
  }

  if (tx_len > 0) {
    tx_buf[tx_len++] = '\n';                // SCPI response terminator
    resp_ready = true;
    stb |= IEEE4882_STB_MAV;
  }
}

//--------------------------------------------------------------------+
// Response transmit helper
//--------------------------------------------------------------------+
static void send_next_chunk(uint32_t req_len)
{
  size_t remaining = tx_len - tx_ix;
  size_t txlen = remaining < req_len ? remaining : req_len;
  bool   eom   = (tx_ix + txlen) == tx_len;
  tud_usbtmc_transmit_dev_msg_data(&tx_buf[tx_ix], txlen, eom, false);
  tx_ix += txlen;
}

//--------------------------------------------------------------------+
// Main-loop hook
//--------------------------------------------------------------------+
void usbtmc_app_task_iter(void)
{
  if (cmd_pending) {
    process_command();
    cmd_pending = false;
  }

  // Host already sent its IN request and was NAKed; now the data exists.
  if (resp_ready && bulkin_requested && tx_ix == 0) {
    bulkin_requested = false;
    send_next_chunk(msg_req_len);
  }
}

//--------------------------------------------------------------------+
// TinyUSB USBTMC callbacks (called from tud_task) -- keep these short
//--------------------------------------------------------------------+
void tud_usbtmc_open_cb(uint8_t interface_id)
{
  printf("open\n");
  (void)interface_id;
  tud_usbtmc_start_bus_read();
}

#if (CFG_TUD_USBTMC_ENABLE_488)
usbtmc_response_capabilities_488_t const *
#else
usbtmc_response_capabilities_t const *
#endif
tud_usbtmc_get_capabilities_cb(void)
{
  printf("caps\n");
  return &tud_usbtmc_app_capabilities;
}

bool tud_usbtmc_msg_trigger_cb(usbtmc_msg_generic_t *msg)
{
  (void)msg;
  // TODO: could map *TRG / GET to a single-shot acquisition request
  stb |= IEEE4882_STB_SRQ;
  return true;
}

bool tud_usbtmc_msgBulkOut_start_cb(usbtmc_msg_request_dev_dep_out const *msgHeader)
{
  printf("out_start\n");
  rx_len = 0;
  if (msgHeader->TransferSize >= RX_BUF_SZ) {
    push_error(-102, "Syntax error: command too long");
    return false;
  }
  return true;
}

bool tud_usbtmc_msg_data_cb(void *data, size_t len, bool transfer_complete)
{
  printf("data %u\n", (unsigned)len);
  if (rx_len + len >= RX_BUF_SZ) {
    rx_len = 0;
    push_error(-102, "Syntax error: command too long");
    return false;
  }
  memcpy(&rx_buf[rx_len], data, len);
  rx_len += len;

  if (transfer_complete) {
    cmd_pending = true;       // main loop will parse it
  }
  tud_usbtmc_start_bus_read();
  return true;
}

bool tud_usbtmc_msgBulkIn_request_cb(usbtmc_msg_request_dev_dep_in const *request)
{
  printf("in_req\n");
  msg_req_len = request->TransferSize;

  if (resp_ready) {
    // first chunk, or continuation chunk of a longer response
    send_next_chunk(msg_req_len);
  } else {
    // No response yet: NAK (do NOT stall). The main loop sends it when ready.
    bulkin_requested = true;
  }
  return true;
}

bool tud_usbtmc_msgBulkIn_complete_cb(void)
{
  if (tx_ix >= tx_len) {                       // whole response delivered
    resp_ready = false;
    bulkin_requested = false;
    tx_len = 0;
    tx_ix  = 0;
    stb   &= (uint8_t)~IEEE4882_STB_MAV;
  }
  tud_usbtmc_start_bus_read();
  return true;
}

//--------------------------------------------------------------------+
// Clear / abort handling
//--------------------------------------------------------------------+
static void reset_comm_state(void)
{
  rx_len = 0;
  tx_len = 0;
  tx_ix  = 0;
  cmd_pending = false;
  resp_ready = false;
  bulkin_requested = false;
  stb = 0;
}

bool tud_usbtmc_initiate_clear_cb(uint8_t *tmcResult)
{
  printf("init_clear\n");
  *tmcResult = USBTMC_STATUS_SUCCESS;
  reset_comm_state();
  return true;
}

bool tud_usbtmc_check_clear_cb(usbtmc_get_clear_status_rsp_t *rsp)
{
  printf("check_clear\n");
  reset_comm_state();
  rsp->USBTMC_status = USBTMC_STATUS_SUCCESS;
  rsp->bmClear.BulkInFifoBytes = 0u;
  return true;
}

bool tud_usbtmc_initiate_abort_bulk_in_cb(uint8_t *tmcResult)
{
  bulkin_requested = false;
  *tmcResult = USBTMC_STATUS_SUCCESS;
  return true;
}

bool tud_usbtmc_check_abort_bulk_in_cb(usbtmc_check_abort_bulk_rsp_t *rsp)
{
  (void)rsp;
  tud_usbtmc_start_bus_read();
  return true;
}

bool tud_usbtmc_initiate_abort_bulk_out_cb(uint8_t *tmcResult)
{
  *tmcResult = USBTMC_STATUS_SUCCESS;
  return true;
}

bool tud_usbtmc_check_abort_bulk_out_cb(usbtmc_check_abort_bulk_rsp_t *rsp)
{
  (void)rsp;
  tud_usbtmc_start_bus_read();
  return true;
}

void tud_usbtmc_bulkIn_clearFeature_cb(void)
{
  printf("in_clearfeat\n");
}

void tud_usbtmc_bulkOut_clearFeature_cb(void)
{
  printf("out_clearfeat\n");
  tud_usbtmc_start_bus_read();
}

//--------------------------------------------------------------------+
// Status byte / indicator
//--------------------------------------------------------------------+
uint8_t tud_usbtmc_get_stb_cb(uint8_t *tmcResult)
{
  printf("stb\n");
  uint8_t old_status = stb;
  stb = (uint8_t)(stb & ~IEEE4882_STB_SRQ);    // reading clears SRQ
  *tmcResult = USBTMC_STATUS_SUCCESS;
  return old_status;
}

bool tud_usbtmc_indicator_pulse_cb(tusb_control_request_t const *msg, uint8_t *tmcResult)
{
  (void)msg;
  // Optional: blink an LED here. Nothing required for VISA to work.
  *tmcResult = USBTMC_STATUS_SUCCESS;
  return true;
}