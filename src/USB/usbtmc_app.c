/*
 * The MIT License (MIT)
 *
 * Copyright (c) 2019 Nathan Conrad
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 */

/*
 * This file is the TinyUSB usbtmc example (usbtmc_app.c) with MINIMAL changes.
 * Every difference from the example is marked "CHANGED:" or "ADDED:".
 *
 * OWNERSHIP: everything runs on core 0. The USB callbacks (called from
 * tud_task) only copy bytes. Commands are parsed and executed in
 * usbtmc_app_task_iter() (state 1 of the example's state machine). Acquisition
 * is only ever changed by sending a request through the scope_ctrl queue.
 */

#include <string.h>
#include <stdlib.h>     /* atoi */
#include <stdio.h>      // ADDED: snprintf
#include <ctype.h>      // ADDED: islower / toupper for the SCPI header matcher
#include "tusb.h"
#include <stdbool.h>
#include "pico/stdlib.h"
#include "pico/unique_id.h"
#include "USB_include/usbtmc_app.h"
#include "USB_include/USB_queue_linker.h"

// CHANGED: the example got board_millis() from TinyUSB's BSP, which this
// build does not have. Same meaning, built on the pico-sdk timer.
#define board_millis()  to_ms_since_boot(get_absolute_time())

#if (CFG_TUD_USBTMC_ENABLE_488)
static usbtmc_response_capabilities_488_t const
#else
static usbtmc_response_capabilities_t const
#endif
tud_usbtmc_app_capabilities  =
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
      .DT1 =0,
    }
#endif
};

#define IEEE4882_STB_QUESTIONABLE (0x08u)
#define IEEE4882_STB_MAV          (0x10u)
#define IEEE4882_STB_SER          (0x20u)
#define IEEE4882_STB_SRQ          (0x40u)

// NOTE: no longer used. *IDN? is now answered by the SCPI parser below.
static const char idn[] = "TinyUSB,ModelNumber,SerialNumber,FirmwareVer123456\r\n";
static volatile uint8_t status;

// 0=not query, 1=queried, 2=delay,set(MAV), 3=delay 4=ready?
// (to simulate delay)
static volatile uint16_t queryState = 0;
static volatile uint32_t queryDelayStart;
static volatile uint32_t bulkInStarted;
static volatile uint32_t idnQuery;

static uint32_t resp_delay = 0u; // CHANGED: was 125u (artificial test delay); 0 = reply immediately
static size_t buffer_len;
static size_t buffer_tx_ix; // for transmitting using multiple transfers
// CHANGED (waveform): was 225 bytes. It now has to hold the largest response, a waveform
// block = 16 bytes of header room + 2 bytes/sample * 4096 samples + '\n'.
static uint8_t buffer[8320];
static bool wave_requested;   // ADDED (waveform): set by WAVeform:DATA?, handled in scpi_execute()


//--------------------------------------------------------------------+
// ADDED: minimal SCPI parser + error queue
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

// Pattern "SYSTem:ERRor?" matches SYST:ERR?, SYSTEM:ERROR?, syst:error? ...
// (uppercase letters are required, lowercase letters are optional)
static bool mnem_match(const char *c, size_t cl, const char *p, size_t pl)
{
  char longf[24], shortf[24];
  size_t ll = 0, sl = 0;

  for (size_t i = 0; i < pl && ll < sizeof(longf) - 1; i++) {
    char ch = p[i];
    if (islower((unsigned char)ch)) {
      longf[ll++] = (char)toupper((unsigned char)ch);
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

// Execute one command. Writes response text into 'resp'; returns true if there
// is a response (queries). Non-query commands return false.
static bool exec_command(char *hdr, char *args, char *resp, size_t resp_sz)
{
  bool is_query = (hdr[strlen(hdr) - 1] == '?');

  if (match(hdr, "*IDN?")) {
    char id[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
    pico_get_unique_board_id_string(id, sizeof(id));
    snprintf(resp, resp_sz, "ECE362,ProtonScope,%s,0.1", id);
    return true;
  }
  if (match(hdr, "*RST")) {
    // TODO: reset acquisition settings to defaults (via the scope_ctrl queue)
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

  // ----- acquisition control (goes through the queue to core 1) -----
  if (match(hdr, "RUN") || match(hdr, "STOP") || match(hdr, "SINGle")) {
    if (*args) { push_error(-108, "Parameter not allowed"); return false; }
    scope_cmd_t c = match(hdr, "RUN") ? CMD_RUN : match(hdr, "STOP") ? CMD_STOP : CMD_SINGLE;
    if (!scope_ctrl_send(c)) push_error(-200, "Execution error: command queue full");
    return false;
  }
  if (match(hdr, "ACQuire:STATe?")) {
    static const char *const names[] = { "STOP", "RUN", "ARMED", "DONE" };
    snprintf(resp, resp_sz, "%s", names[scope_ctrl_get_state()]);
    return true;
  }

  // ----- automatic measurements -----
  if (match(hdr, "MEASure:FREQuency?") || match(hdr, "MEASure:PERiod?") ||
      match(hdr, "MEASure:VOLTage:AVERage?")) {
    float f, p, v;
    if (!scope_get_measurements(&f, &p, &v)) {
      push_error(-230, "Data corrupt or stale: no measurement available");
      snprintf(resp, resp_sz, "-230,\"No measurement available\"");
      return true;
    }
    if (match(hdr, "MEASure:FREQuency?"))   snprintf(resp, resp_sz, "%.3f", f);
    else if (match(hdr, "MEASure:PERiod?")) snprintf(resp, resp_sz, "%.9f", p);
    else                                    snprintf(resp, resp_sz, "%.4f", v);
    return true;
  }

  // ----- waveform readout (ADDED) -----
  // WAVeform:DATA? must be sent on its own (not combined with ';').
  if (match(hdr, "WAVeform:DATA?")) {
    wave_requested = true;          // binary block is built in scpi_execute()
    return false;
  }
  if (match(hdr, "WAVeform:XINCrement?")) {      // seconds between samples
    snprintf(resp, resp_sz, "%.9f", 1.0 / (double)scope_get_sample_rate_hz());
    return true;
  }
  if (match(hdr, "WAVeform:YINCrement?")) {      // volts per ADC count (12-bit, 3.3 V)
    snprintf(resp, resp_sz, "%.9f", 3.3 / 4096.0);
    return true;
  }

  // ----- ADD MORE COMMANDS ABOVE THIS LINE -----

  push_error(-113, "Undefined header");
  if (is_query) {
    snprintf(resp, resp_sz, "-113,\"Undefined header\"");
    return true;
  }
  return false;
}

// ADDED (waveform): build an IEEE 488.2 definite-length block in 'buffer':
//     #<digits-of-length><length><int16 little-endian samples>\n
// e.g. "#48192" + 8192 bytes + "\n". With no data it returns the empty block
// "#10\n" and queues error -230, so the host always gets a defined reply.
static bool build_waveform_block(void)
{
  // Samples go in at offset 16 first (the header is at most 12 bytes), then the
  // header is written and the samples are moved up against it.
  size_t n = scope_get_waveform(&buffer[16], sizeof(buffer) - 17);
  if (n == 0) {
    push_error(-230, "Data corrupt or stale: no waveform available");
    memcpy(buffer, "#10\n", 4);
    buffer_len = 4;
    buffer_tx_ix = 0;
    return true;
  }

  char lenstr[12];
  int dl = snprintf(lenstr, sizeof(lenstr), "%u", (unsigned)n);
  size_t hlen = 2u + (size_t)dl;
  buffer[0] = '#';
  buffer[1] = (uint8_t)('0' + dl);
  memcpy(&buffer[2], lenstr, (size_t)dl);
  memmove(&buffer[hlen], &buffer[16], n);
  buffer[hlen + n] = '\n';

  buffer_len = hlen + n + 1u;
  buffer_tx_ix = 0;
  return true;
}

// Parse the command text in buffer[0..buffer_len). If a response is produced,
// it replaces the buffer contents (so the example's transmit code sends it)
// and this returns true. Returns false when there is nothing to send back.
static bool scpi_execute(void)
{
  char out[224];                     // CHANGED: text responses only. 'buffer' is now ~8 KB,
                                     // too big for the stack, and waveform data is built directly in it.
  size_t out_len = 0;
  wave_requested = false;

  buffer[buffer_len] = 0;            // room guaranteed by the length check in msg_data_cb
  char *msg = (char *)buffer;

  size_t n = strlen(msg);            // strip trailing CR / LF / spaces
  while (n > 0 && (msg[n - 1] == '\n' || msg[n - 1] == '\r' || msg[n - 1] == ' ')) msg[--n] = 0;

  char *save = msg;
  while (save) {
    char *seg = save;
    char *semi = strchr(seg, ';');   // ';' separates multiple commands
    if (semi) { *semi = 0; save = semi + 1; } else { save = NULL; }

    while (*seg == ' ') seg++;
    if (*seg == 0) continue;

    char *args = strchr(seg, ' ');   // header ends at the first space
    if (args) { *args++ = 0; while (*args == ' ') args++; } else { args = seg + strlen(seg); }

    char resp[128];
    resp[0] = 0;
    if (exec_command(seg, args, resp, sizeof(resp))) {
      size_t rl = strlen(resp);
      if (out_len + rl + 2 > sizeof(out)) {      // ';' separator + final '\n'
        push_error(-225, "Out of memory");
        continue;
      }
      if (out_len > 0) out[out_len++] = ';';
      memcpy(&out[out_len], resp, rl);
      out_len += rl;
    }
  }

  if (wave_requested) {              // ADDED (waveform): binary reply replaces any text
    wave_requested = false;
    return build_waveform_block();
  }

  if (out_len == 0) return false;

  out[out_len++] = '\n';             // SCPI response terminator
  memcpy(buffer, out, out_len);
  buffer_len = out_len;
  buffer_tx_ix = 0;
  return true;
}


void tud_usbtmc_open_cb(uint8_t interface_id)
{
  (void)interface_id;
  tud_usbtmc_start_bus_read();
}

#if (CFG_TUD_USBTMC_ENABLE_488)
usbtmc_response_capabilities_488_t const *
#else
usbtmc_response_capabilities_t const *
#endif
tud_usbtmc_get_capabilities_cb()
{
  return &tud_usbtmc_app_capabilities;
}


bool tud_usbtmc_msg_trigger_cb(usbtmc_msg_generic_t* msg) {
  (void)msg;
  // Let trigger set the SRQ
  status |= IEEE4882_STB_SRQ;
  return true;
}

bool tud_usbtmc_msgBulkOut_start_cb(usbtmc_msg_request_dev_dep_out const * msgHeader)
{
  (void)msgHeader;
  buffer_len = 0;
  if(msgHeader->TransferSize > sizeof(buffer))
  {

    return false;
  }
  return true;
}

bool tud_usbtmc_msg_data_cb(void *data, size_t len, bool transfer_complete)
{
  // If transfer isn't finished, we just ignore it (for now)

  if(len + buffer_len < sizeof(buffer))
  {
    memcpy(&(buffer[buffer_len]), data, len);
    buffer_len += len;
  }
  else
  {
    return false; // buffer overflow!
  }
  queryState = transfer_complete;
  idnQuery = 0;

  // CHANGED: the example special-cased "*IDN?" here with a fixed string.
  // Removed so that *IDN? goes through the same parser as every other command.

  if ( transfer_complete &&
       (!strncmp("delay ", data, 5) || !strncmp("DELAY ", data, 5)) )
  {
    queryState = 0;
    int d = atoi((char*)data + 5);
    if(d > 10000)
      d = 10000;
    if(d<0)
      d=0;
    resp_delay = (uint32_t)d;
  }
  tud_usbtmc_start_bus_read();
  return true;
}

bool tud_usbtmc_msgBulkIn_complete_cb()
{
  if((buffer_tx_ix == buffer_len) || idnQuery) // done
  {
    status &= (uint8_t)~(IEEE4882_STB_MAV); // clear MAV
    queryState = 0;
    bulkInStarted = 0;
    buffer_tx_ix = 0;
  }
  tud_usbtmc_start_bus_read();

  return true;
}

static unsigned int msgReqLen;

bool tud_usbtmc_msgBulkIn_request_cb(usbtmc_msg_request_dev_dep_in const * request)
{
  msgReqLen = request->TransferSize;

#ifdef xDEBUG
  uart_tx_str_sync("MSG_IN_DATA: Requested!\r\n");
#endif
  if(queryState == 0 || (buffer_tx_ix == 0))
  {
    TU_ASSERT(bulkInStarted == 0);
    bulkInStarted = 1;

    // > If a USBTMC interface receives a Bulk-IN request prior to receiving a USBTMC command message
    //   that expects a response, the device must NAK the request (*not stall*)
  }
  else
  {
    size_t txlen = tu_min32(buffer_len-buffer_tx_ix,msgReqLen);
    tud_usbtmc_transmit_dev_msg_data(&buffer[buffer_tx_ix], txlen,
        (buffer_tx_ix+txlen) == buffer_len, false);
    buffer_tx_ix += txlen;
  }
  // Always return true indicating not to stall the EP.
  return true;
}

void usbtmc_app_task_iter(void) {
  switch(queryState) {
  case 0:
    break;
  case 1:
    // ADDED: run the SCPI parser on the message that just arrived.
    // If the command has no response (RUN, STOP, *CLS ...), go back to idle.
    if (!scpi_execute()) {
      queryState = 0;
      break;
    }
    queryDelayStart = board_millis();
    queryState = 2;
    break;
  case 2:
    if( (board_millis() - queryDelayStart) > resp_delay) {
      queryDelayStart = board_millis();
      queryState=3;
      status |= 0x10u; // MAV
      status |= 0x40u; // SRQ
    }
    break;
  case 3:
    if( (board_millis() - queryDelayStart) > resp_delay) {
      queryState = 4;
    }
    break;
  case 4: // time to transmit;
    if(bulkInStarted && (buffer_tx_ix == 0)) {
      if(idnQuery)
      {
        tud_usbtmc_transmit_dev_msg_data(idn,  tu_min32(sizeof(idn)-1,msgReqLen),true,false);
        queryState = 0;
        bulkInStarted = 0;
      }
      else
      {
        buffer_tx_ix = tu_min32(buffer_len,msgReqLen);
        tud_usbtmc_transmit_dev_msg_data(buffer, buffer_tx_ix, buffer_tx_ix == buffer_len, false);
      }
      // MAV is cleared in the transfer complete callback.
    }
    break;
  default:
    TU_ASSERT(false,);
  }
}

bool tud_usbtmc_initiate_clear_cb(uint8_t *tmcResult)
{
  *tmcResult = USBTMC_STATUS_SUCCESS;
  queryState = 0;
  bulkInStarted = false;
  status = 0;
  return true;
}

bool tud_usbtmc_check_clear_cb(usbtmc_get_clear_status_rsp_t *rsp)
{
  queryState = 0;
  bulkInStarted = false;
  status = 0;
  buffer_tx_ix = 0u;
  buffer_len = 0u;
  rsp->USBTMC_status = USBTMC_STATUS_SUCCESS;
  rsp->bmClear.BulkInFifoBytes = 0u;
  return true;
}
bool tud_usbtmc_initiate_abort_bulk_in_cb(uint8_t *tmcResult)
{
  bulkInStarted = 0;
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
}
void tud_usbtmc_bulkOut_clearFeature_cb(void)
{
  tud_usbtmc_start_bus_read();
}

// Return status byte, but put the transfer result status code in the rspResult argument.
uint8_t tud_usbtmc_get_stb_cb(uint8_t *tmcResult)
{
  uint8_t old_status = status;
  status = (uint8_t)(status & ~(IEEE4882_STB_SRQ)); // clear SRQ

  *tmcResult = USBTMC_STATUS_SUCCESS;
  // Increment status so that we see different results on each read...

  return old_status;
}

bool tud_usbtmc_indicator_pulse_cb(tusb_control_request_t const * msg, uint8_t *tmcResult)
{
  (void)msg;
  // CHANGED: the example called led_indicator_pulse(), which is defined in the
  // example's main.c and does not exist in this project. Not needed for VISA.
  *tmcResult = USBTMC_STATUS_SUCCESS;
  return true;
}

// /*
//  * The MIT License (MIT)
//  *
//  * Copyright (c) 2019 Nathan Conrad
//  *
//  * Permission is hereby granted, free of charge, to any person obtaining a copy
//  * of this software and associated documentation files (the "Software"), to deal
//  * in the Software without restriction, including without limitation the rights
//  * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
//  * copies of the Software, and to permit persons to whom the Software is
//  * furnished to do so, subject to the following conditions:
//  *
//  * The above copyright notice and this permission notice shall be included in
//  * all copies or substantial portions of the Software.
//  *
//  * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
//  * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
//  * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
//  * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
//  * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
//  * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
//  * THE SOFTWARE.
//  *
//  */

// /*
//  * This file is the TinyUSB usbtmc example (usbtmc_app.c) with MINIMAL changes.
//  * Every difference from the example is marked "CHANGED:" or "ADDED:".
//  *
//  * OWNERSHIP: everything runs on core 0. The USB callbacks (called from
//  * tud_task) only copy bytes. Commands are parsed and executed in
//  * usbtmc_app_task_iter() (state 1 of the example's state machine). Acquisition
//  * is only ever changed by sending a request through the scope_ctrl queue.
//  */

// #include <string.h>
// #include <stdlib.h>     /* atoi */
// #include <stdio.h>      // ADDED: snprintf
// #include <ctype.h>      // ADDED: islower / toupper for the SCPI header matcher
// #include "tusb.h"
// #include <stdbool.h>
// #include "pico/stdlib.h"
// #include "pico/unique_id.h"
// #include "USB_include/usbtmc_app.h"
// #include "USB_include/USB_queue_linker.h"

// // added board_milis def
// #define board_millis()  to_ms_since_boot(get_absolute_time())

// #if (CFG_TUD_USBTMC_ENABLE_488)
// static usbtmc_response_capabilities_488_t const
// #else
// static usbtmc_response_capabilities_t const
// #endif
// tud_usbtmc_app_capabilities  =
// {
//     .USBTMC_status = USBTMC_STATUS_SUCCESS,
//     .bcdUSBTMC = USBTMC_VERSION,
//     .bmIntfcCapabilities =
//     {
//         .listenOnly = 0,
//         .talkOnly = 0,
//         .supportsIndicatorPulse = 1
//     },
//     .bmDevCapabilities = {
//         .canEndBulkInOnTermChar = 0
//     },

// #if (CFG_TUD_USBTMC_ENABLE_488)
//     .bcdUSB488 = USBTMC_488_VERSION,
//     .bmIntfcCapabilities488 =
//     {
//         .supportsTrigger = 1,
//         .supportsREN_GTL_LLO = 0,
//         .is488_2 = 1
//     },
//     .bmDevCapabilities488 =
//     {
//       .SCPI = 1,
//       .SR1 = 0,
//       .RL1 = 0,
//       .DT1 =0,
//     }
// #endif
// };

// #define IEEE4882_STB_QUESTIONABLE (0x08u)
// #define IEEE4882_STB_MAV          (0x10u)
// #define IEEE4882_STB_SER          (0x20u)
// #define IEEE4882_STB_SRQ          (0x40u)

// // no longer used. *IDN? is now answered by the SCPI parser below.
// static const char idn[] = "TinyUSB,ModelNumber,SerialNumber,FirmwareVer123456\r\n";
// //static const char idn[] = "TinyUSB,ModelNumber,SerialNumber,FirmwareVer and a bunch of other text to make it longer than a packet, perhaps? lets make it three transfers...\n";
// static volatile uint8_t status;

// // 0=not query, 1=queried, 2=delay,set(MAV), 3=delay 4=ready?
// // (to simulate delay)
// static volatile uint16_t queryState = 0;
// static volatile uint32_t queryDelayStart;
// static volatile uint32_t bulkInStarted;
// static volatile uint32_t idnQuery;

// static uint32_t resp_delay = 0u; // CHANGED: was 125u (artificial test delay); 0 = reply immediately
// static size_t buffer_len;
// static size_t buffer_tx_ix; // for transmitting using multiple transfers
// static uint8_t buffer[225]; // A few packets long should be enough. (grow this for waveform data later)


// //--------------------------------------------------------------------+
// // ADDED: minimal SCPI parser + error queue
// //--------------------------------------------------------------------+
// #define ERRQ_LEN 8
// typedef struct { int16_t code; const char *msg; } scpi_err_t;
// static scpi_err_t errq[ERRQ_LEN];
// static uint8_t err_head, err_count;

// static void push_error(int16_t code, const char *msg)
// {
//   if (err_count >= ERRQ_LEN) {
//     errq[(err_head + ERRQ_LEN - 1) % ERRQ_LEN] = (scpi_err_t){ -350, "Queue overflow" };
//     return;
//   }
//   errq[(err_head + err_count) % ERRQ_LEN] = (scpi_err_t){ code, msg };
//   err_count++;
// }

// static scpi_err_t pop_error(void)
// {
//   if (err_count == 0) return (scpi_err_t){ 0, "No error" };
//   scpi_err_t e = errq[err_head];
//   err_head = (err_head + 1) % ERRQ_LEN;
//   err_count--;
//   return e;
// }

// // Pattern "SYSTem:ERRor?" matches SYST:ERR?, SYSTEM:ERROR?, syst:error? ...
// // (uppercase letters are required, lowercase letters are optional)
// static bool mnem_match(const char *c, size_t cl, const char *p, size_t pl)
// {
//   char longf[24], shortf[24];
//   size_t ll = 0, sl = 0;

//   for (size_t i = 0; i < pl && ll < sizeof(longf) - 1; i++) {
//     char ch = p[i];
//     if (islower((unsigned char)ch)) {
//       longf[ll++] = (char)toupper((unsigned char)ch);
//     } else {
//       longf[ll++] = ch;
//       shortf[sl++] = ch;
//     }
//   }
//   longf[ll] = 0;
//   shortf[sl] = 0;

//   char up[24];
//   if (cl >= sizeof(up)) return false;
//   for (size_t i = 0; i < cl; i++) up[i] = (char)toupper((unsigned char)c[i]);
//   up[cl] = 0;

//   return (strcmp(up, longf) == 0) || (strcmp(up, shortf) == 0);
// }

// static bool match(const char *cmd, const char *pat)
// {
//   if (*cmd == ':') cmd++;
//   for (;;) {
//     const char *ce = strchr(cmd, ':');
//     const char *pe = strchr(pat, ':');
//     size_t cl = ce ? (size_t)(ce - cmd) : strlen(cmd);
//     size_t pl = pe ? (size_t)(pe - pat) : strlen(pat);
//     if (!mnem_match(cmd, cl, pat, pl)) return false;
//     if (!ce || !pe) return (!ce && !pe);
//     cmd = ce + 1;
//     pat = pe + 1;
//   }
// }

// // Execute one command. Writes response text into 'resp'; returns true if there
// // is a response (queries). Non-query commands return false.
// static bool exec_command(char *hdr, char *args, char *resp, size_t resp_sz)
// {
//   bool is_query = (hdr[strlen(hdr) - 1] == '?');

//   if (match(hdr, "*IDN?")) {
//     char id[2 * PICO_UNIQUE_BOARD_ID_SIZE_BYTES + 1];
//     pico_get_unique_board_id_string(id, sizeof(id));
//     snprintf(resp, resp_sz, "ECE362,ProtonScope,%s,0.1", id);
//     return true;
//   }
//   if (match(hdr, "*RST")) {
//     // TODO: reset acquisition settings to defaults (via the scope_ctrl queue)
//     return false;
//   }
//   if (match(hdr, "*CLS")) {
//     err_count = 0;
//     err_head = 0;
//     return false;
//   }
//   if (match(hdr, "*OPC?")) {
//     snprintf(resp, resp_sz, "1");
//     return true;
//   }
//   if (match(hdr, "*OPC")) {
//     return false;
//   }
//   if (match(hdr, "SYSTem:ERRor?")) {
//     scpi_err_t e = pop_error();
//     snprintf(resp, resp_sz, "%d,\"%s\"", (int)e.code, e.msg);
//     return true;
//   }

//   // ----- acquisition control (goes through the queue to core 1) -----
//   if (match(hdr, "RUN") || match(hdr, "STOP") || match(hdr, "SINGle")) {
//     if (*args) { push_error(-108, "Parameter not allowed"); return false; }
//     scope_cmd_t c = match(hdr, "RUN") ? CMD_RUN : match(hdr, "STOP") ? CMD_STOP : CMD_SINGLE;
//     if (!scope_ctrl_send(c)) push_error(-200, "Execution error: command queue full");
//     return false;
//   }
//   if (match(hdr, "ACQuire:STATe?")) {
//     static const char *const names[] = { "STOP", "RUN", "ARMED", "DONE" };
//     snprintf(resp, resp_sz, "%s", names[scope_ctrl_get_state()]);
//     return true;
//   }

//   // ----- automatic measurements -----
//   if (match(hdr, "MEASure:FREQuency?") || match(hdr, "MEASure:PERiod?") ||
//       match(hdr, "MEASure:VOLTage:AVERage?")) {
//     float f, p, v;
//     if (!scope_get_measurements(&f, &p, &v)) {
//       push_error(-230, "Data corrupt or stale: no measurement available");
//       snprintf(resp, resp_sz, "-230,\"No measurement available\"");
//       return true;
//     }
//     if (match(hdr, "MEASure:FREQuency?"))   snprintf(resp, resp_sz, "%.3f", f);
//     else if (match(hdr, "MEASure:PERiod?")) snprintf(resp, resp_sz, "%.9f", p);
//     else                                    snprintf(resp, resp_sz, "%.4f", v);
//     return true;
//   }

//   // ----- ADD MORE COMMANDS ABOVE THIS LINE -----

//   push_error(-113, "Undefined header");
//   if (is_query) {
//     snprintf(resp, resp_sz, "-113,\"Undefined header\"");
//     return true;
//   }
//   return false;
// }

// // Parse the command text in buffer[0..buffer_len). If a response is produced,
// // it replaces the buffer contents (so the example's transmit code sends it)
// // and this returns true. Returns false when there is nothing to send back.
// static bool scpi_execute(void)
// {
//   char out[sizeof(buffer)];
//   size_t out_len = 0;

//   buffer[buffer_len] = 0;            // room guaranteed by the length check in msg_data_cb
//   char *msg = (char *)buffer;

//   size_t n = strlen(msg);            // strip trailing CR / LF / spaces
//   while (n > 0 && (msg[n - 1] == '\n' || msg[n - 1] == '\r' || msg[n - 1] == ' ')) msg[--n] = 0;

//   char *save = msg;
//   while (save) {
//     char *seg = save;
//     char *semi = strchr(seg, ';');   // ';' separates multiple commands
//     if (semi) { *semi = 0; save = semi + 1; } else { save = NULL; }

//     while (*seg == ' ') seg++;
//     if (*seg == 0) continue;

//     char *args = strchr(seg, ' ');   // header ends at the first space
//     if (args) { *args++ = 0; while (*args == ' ') args++; } else { args = seg + strlen(seg); }

//     char resp[128];
//     resp[0] = 0;
//     if (exec_command(seg, args, resp, sizeof(resp))) {
//       size_t rl = strlen(resp);
//       if (out_len + rl + 2 > sizeof(out)) {      // ';' separator + final '\n'
//         push_error(-225, "Out of memory");
//         continue;
//       }
//       if (out_len > 0) out[out_len++] = ';';
//       memcpy(&out[out_len], resp, rl);
//       out_len += rl;
//     }
//   }

//   if (out_len == 0) return false;

//   out[out_len++] = '\n';             // SCPI response terminator
//   memcpy(buffer, out, out_len);
//   buffer_len = out_len;
//   buffer_tx_ix = 0;
//   return true;
// }

// //------------------------------------------------------------
// // back to og code 
// void tud_usbtmc_open_cb(uint8_t interface_id)
// {
//   (void)interface_id;
//   tud_usbtmc_start_bus_read();
// }

// #if (CFG_TUD_USBTMC_ENABLE_488)
// usbtmc_response_capabilities_488_t const *
// #else
// usbtmc_response_capabilities_t const *
// #endif
// tud_usbtmc_get_capabilities_cb()
// {
//   return &tud_usbtmc_app_capabilities;
// }


// bool tud_usbtmc_msg_trigger_cb(usbtmc_msg_generic_t* msg) {
//   (void)msg;
//   // Let trigger set the SRQ
//   status |= IEEE4882_STB_SRQ;
//   return true;
// }

// bool tud_usbtmc_msgBulkOut_start_cb(usbtmc_msg_request_dev_dep_out const * msgHeader)
// {
//   (void)msgHeader;
//   buffer_len = 0;
//   if(msgHeader->TransferSize > sizeof(buffer))
//   {

//     return false;
//   }
//   return true;
// }

// bool tud_usbtmc_msg_data_cb(void *data, size_t len, bool transfer_complete)
// {
//   // If transfer isn't finished, we just ignore it (for now)

//   if(len + buffer_len < sizeof(buffer))
//   {
//     memcpy(&(buffer[buffer_len]), data, len);
//     buffer_len += len;
//   }
//   else
//   {
//     return false; // buffer overflow!
//   }
//   queryState = transfer_complete;
//   idnQuery = 0;

//   // remove and defined above 
//   // if ( transfer_complete && (len >= 4) &&
//   //      (!strncmp("*idn?", data, 4) || !strncmp("*IDN?", data, 4)) )
//   // {
//   //   idnQuery = 1;
//   // }

//   if ( transfer_complete &&
//        (!strncmp("delay ", data, 5) || !strncmp("DELAY ", data, 5)) )
//   {
//     queryState = 0;
//     int d = atoi((char*)data + 5);
//     if(d > 10000)
//       d = 10000;
//     if(d<0)
//       d=0;
//     resp_delay = (uint32_t)d;
//   }
//   tud_usbtmc_start_bus_read();
//   return true;
// }

// bool tud_usbtmc_msgBulkIn_complete_cb()
// {
//   if((buffer_tx_ix == buffer_len) || idnQuery) // done
//   {
//     status &= (uint8_t)~(IEEE4882_STB_MAV); // clear MAV
//     queryState = 0;
//     bulkInStarted = 0;
//     buffer_tx_ix = 0;
//   }
//   tud_usbtmc_start_bus_read();

//   return true;
// }

// static unsigned int msgReqLen;

// bool tud_usbtmc_msgBulkIn_request_cb(usbtmc_msg_request_dev_dep_in const * request)
// {
//   msgReqLen = request->TransferSize;

// #ifdef xDEBUG
//   uart_tx_str_sync("MSG_IN_DATA: Requested!\r\n");
// #endif
//   if(queryState == 0 || (buffer_tx_ix == 0))
//   {
//     TU_ASSERT(bulkInStarted == 0);
//     bulkInStarted = 1;

//     // > If a USBTMC interface receives a Bulk-IN request prior to receiving a USBTMC command message
//     //   that expects a response, the device must NAK the request (*not stall*)
//   }
//   else
//   {
//     size_t txlen = tu_min32(buffer_len-buffer_tx_ix,msgReqLen);
//     tud_usbtmc_transmit_dev_msg_data(&buffer[buffer_tx_ix], txlen,
//         (buffer_tx_ix+txlen) == buffer_len, false);
//     buffer_tx_ix += txlen;
//   }
//   // Always return true indicating not to stall the EP.
//   return true;
// }

// void usbtmc_app_task_iter(void) {
//   switch(queryState) {
//   case 0:
//     break;
//   case 1: //changed not rlly sure why
//     // ADDED: run the SCPI parser on the message that just arrived.
//     // If the command has no response (RUN, STOP, *CLS ...), go back to idle.
//     if (!scpi_execute()) {
//       queryState = 0;
//       break;
//     }
//     queryDelayStart = board_millis();
//     queryState = 2;
//     break;
//   case 2:
//     if( (board_millis() - queryDelayStart) > resp_delay) {
//       queryDelayStart = board_millis();
//       queryState=3;
//       status |= 0x10u; // MAV
//       status |= 0x40u; // SRQ
//     }
//     break;
//   case 3:
//     if( (board_millis() - queryDelayStart) > resp_delay) {
//       queryState = 4;
//     }
//     break;
//   case 4: // time to transmit;
//     if(bulkInStarted && (buffer_tx_ix == 0)) {
//       if(idnQuery)
//       {
//         tud_usbtmc_transmit_dev_msg_data(idn,  tu_min32(sizeof(idn)-1,msgReqLen),true,false);
//         queryState = 0;
//         bulkInStarted = 0;
//       }
//       else
//       {
//         buffer_tx_ix = tu_min32(buffer_len,msgReqLen);
//         tud_usbtmc_transmit_dev_msg_data(buffer, buffer_tx_ix, buffer_tx_ix == buffer_len, false);
//       }
//       // MAV is cleared in the transfer complete callback.
//     }
//     break;
//   default:
//     TU_ASSERT(false,);
//   }
// }

// bool tud_usbtmc_initiate_clear_cb(uint8_t *tmcResult)
// {
//   *tmcResult = USBTMC_STATUS_SUCCESS;
//   queryState = 0;
//   bulkInStarted = false;
//   status = 0;
//   return true;
// }

// bool tud_usbtmc_check_clear_cb(usbtmc_get_clear_status_rsp_t *rsp)
// {
//   queryState = 0;
//   bulkInStarted = false;
//   status = 0;
//   buffer_tx_ix = 0u;
//   buffer_len = 0u;
//   rsp->USBTMC_status = USBTMC_STATUS_SUCCESS;
//   rsp->bmClear.BulkInFifoBytes = 0u;
//   return true;
// }
// bool tud_usbtmc_initiate_abort_bulk_in_cb(uint8_t *tmcResult)
// {
//   bulkInStarted = 0;
//   *tmcResult = USBTMC_STATUS_SUCCESS;
//   return true;
// }
// bool tud_usbtmc_check_abort_bulk_in_cb(usbtmc_check_abort_bulk_rsp_t *rsp)
// {
//   (void)rsp;
//   tud_usbtmc_start_bus_read();
//   return true;
// }

// bool tud_usbtmc_initiate_abort_bulk_out_cb(uint8_t *tmcResult)
// {
//   *tmcResult = USBTMC_STATUS_SUCCESS;
//   return true;

// }
// bool tud_usbtmc_check_abort_bulk_out_cb(usbtmc_check_abort_bulk_rsp_t *rsp)
// {
//   (void)rsp;
//   tud_usbtmc_start_bus_read();
//   return true;
// }

// void tud_usbtmc_bulkIn_clearFeature_cb(void)
// {
// }
// void tud_usbtmc_bulkOut_clearFeature_cb(void)
// {
//   tud_usbtmc_start_bus_read();
// }

// // Return status byte, but put the transfer result status code in the rspResult argument.
// uint8_t tud_usbtmc_get_stb_cb(uint8_t *tmcResult)
// {
//   uint8_t old_status = status;
//   status = (uint8_t)(status & ~(IEEE4882_STB_SRQ)); // clear SRQ

//   *tmcResult = USBTMC_STATUS_SUCCESS;
//   // Increment status so that we see different results on each read...

//   return old_status;
// }

// bool tud_usbtmc_indicator_pulse_cb(tusb_control_request_t const * msg, uint8_t *tmcResult)
// {
//   (void)msg;
//   //led_indicator_pulse(); remove not needed to run, defined elsewhere 
//   *tmcResult = USBTMC_STATUS_SUCCESS;
//   return true;
// }
