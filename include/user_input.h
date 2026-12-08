#pragma once

#include <stdio.h>
#include <stdbool.h>
#include "queue.h"
#include "peripherals.h"
#include "parameters.h"
#include "core1.h"
#include "bmp.h"
#include "core0.h"

typedef enum {
    CH_NONE = -1,
    CH_1, CH_2, CH_3, CH_4,
    CH_COUNT
} CH;

typedef enum {
    CHITEM_NONE = -1,
    CHITEM_INFO, CHITEM_WAVE,
    CHITEM_COUNT
} CHITEM;

typedef enum {
    DISPMODE_NONE = -1,
    DISPMODE_LOGO, DISPMODE_ALL, DISPMODE_CHZOOM,
    DISPMODE_COUNT
} DISPMODE;

typedef enum {
    DISPCALC_NONE = -1,
    DISPCALC_FREQ, DISPCALC_PERIOD, DISPCALC_DUTYCYCLE,
    DISPCALC_COUNT
} DISPCALC;

extern CH selected_ch;
extern CHITEM slected_ch_item;
extern DISPMODE disp_mode;
extern bool lock_wave, prev_lock_wave;
extern uint* core0_cur_buf_ref;
extern DISPCALC disp_calc;

void init_user_input();
void simulate_nav();
void process_nav_input();

typedef struct {
    bool is_enabled;
    bool is_analog;
    void* data_buf0, * data_buf1;
    uint32_t locked_buf_digital[BUF_LEN / NUM_SAMPLE_PINS];
    uint16_t locked_buf_analog[ANALOG_SAMPLES];
    int pin_num;
} Display_Channel;

extern Display_Channel display_channels[4];

extern DISPMODE disp_mode;

extern float ch_zoom, ch_scroll;

void disp_init_channels();
void disp_init_channel(uint ch_num, bool is_enabled, bool is_analog, void* data_buf0, void* data_buf1, int pin_num);
void disp_enable_channel(uint ch_num, bool is_enabled);
u16 disp_get_channel_color(uint ch_num);
void disp_wave(uint ch_num, uint cur_buf);
void disp_info(uint ch_num);
void disp_info_all();
void disp_all(uint cur_buf);
int disp_select_box(int new_ch_num, int old_ch_num, bool is_wave, bool was_wave);
void disp_clear_wave(uint ch_num);
void disp_draw_channels(int cur_buf);
void disp_clear_wave_zoom(uint ch_num);
void disp_wave_zoom(uint ch_num, uint cur_buf);
void disp_waves_all(uint cur_buf);
void disp_axes(uint ch_num);
void disp_cursor(uint selected_ch, uint cur_buf);