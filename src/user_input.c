#include "user_input.h"
#include "waveform_wizards_logo.h"

CH selected_ch = CH_NONE;
CHITEM selected_ch_item = CH_NONE;
DISPMODE disp_mode = DISPMODE_NONE;
bool lock_wave = false, prev_lock_wave = false;
uint* core0_cur_buf_ref;
DISPCALC disp_calc = DISPCALC_FREQ;
int cursor_x = 80;

void init_user_input(uint* core0_cur_buf) {
    core0_cur_buf_ref = core0_cur_buf;
}

void simulate_nav(uint cur_buf) {
    if (disp_mode == DISPMODE_NONE) {
        Picture* logo = load_image(waveform_wizards_logo_raw);
        LCD_DrawPicture(0, 0, logo);
        free_image(logo);
        disp_mode = DISPMODE_LOGO;
    }

    if (lock_wave && !prev_lock_wave) {
        if (display_channels[selected_ch].is_analog)
            memcpy(display_channels[selected_ch].locked_buf_analog, (cur_buf ? display_channels[selected_ch].data_buf1 : display_channels[selected_ch].data_buf0), sizeof(display_channels[selected_ch].locked_buf_analog));
        else
            memcpy(display_channels[selected_ch].locked_buf_digital, (cur_buf ? display_channels[selected_ch].data_buf1 : display_channels[selected_ch].data_buf0), sizeof(display_channels[selected_ch].locked_buf_digital));
    }

    switch (disp_mode) {
        default:
            break;
        case DISPMODE_LOGO:
            break;
        case DISPMODE_ALL:
            //ch_zoom = 1;
            //ch_scroll = 0;
            disp_waves_all(*core0_cur_buf_ref);
            break;
        case DISPMODE_CHZOOM:
            disp_wave_zoom(selected_ch, *core0_cur_buf_ref);
            //disp_axes(selected_ch);
            disp_cursor(selected_ch, *core0_cur_buf_ref);
            break;
    }

    prev_lock_wave = lock_wave;
}

void process_nav_input() {
    uint16_t value;

    while (!key_pop(&value)) {
        switch(value) {
            default:
                break;
            case ((1 << 8) | '1'):
                disp_calc = DISPCALC_FREQ;
                break;
            case ((1 << 8) | '2'):
                disp_calc = DISPCALC_PERIOD;
                break;
            case ((1 << 8) | '3'):
                disp_calc = DISPCALC_DUTYCYCLE;
                break;
            case ((1 << 8) | '4'):
                change_sample_rate();
                break;
        }

        switch (disp_mode) {
            case DISPMODE_LOGO: {
                switch (value) {
                    default:
                        break;
                    case ((1 << 8) | 'Y'):
                        LCD_Clear(BLACK);
                        disp_info_all();    
                        disp_mode = DISPMODE_ALL;
                        break;
                }
            }

            case DISPMODE_ALL: {
                switch (selected_ch) {
                    default:
                        selected_ch = CH_NONE;
                        // fallthrough intentional
                    case CH_NONE:
                        switch (value) {
                            default:
                                break;
                            case ((1 << 8) | 'v'):
                                selected_ch = disp_select_box(CH_1, CH_NONE, false, false);
                                selected_ch_item = CHITEM_INFO;
                                break;
                            case ((1 << 8) | '^'):
                                selected_ch = disp_select_box(CH_4, CH_NONE, false, false);
                                selected_ch_item = CHITEM_INFO;
                                break;
                            case ((1 << 8) | 'Y'):
                                break;
                            case ((1 << 8) | 'X'): {
                                Picture* logo = load_image(waveform_wizards_logo_raw);
                                LCD_DrawPicture(0, 0, logo);
                                free_image(logo);
                                disp_mode = DISPMODE_LOGO;
                            } break;
                        }
                        break;
                    case CH_1: case CH_2: case CH_3: case CH_4:
                        switch (value) {
                            default:
                                break;
                            case ((1 << 8) | 'v'):
                                selected_ch = disp_select_box((selected_ch + 1) % 4, selected_ch, (selected_ch_item == CHITEM_WAVE), (selected_ch_item == CHITEM_WAVE));
                                break;
                            case ((1 << 8) | '^'):
                                selected_ch = disp_select_box((selected_ch - 1 + 4) % 4, selected_ch, (selected_ch_item == CHITEM_WAVE), (selected_ch_item == CHITEM_WAVE));
                                break;
                            case ((1 << 8) | '<'): case ((1 << 8) | '>'):
                                disp_select_box(selected_ch, selected_ch, !(selected_ch_item == CHITEM_WAVE), (selected_ch_item == CHITEM_WAVE));
                                selected_ch_item = (selected_ch_item == CHITEM_WAVE) ? CHITEM_INFO : CHITEM_WAVE;
                                break;
                            case ((1 << 8) | 'Y'):
                                //selected_ch_item = CHITEM_PIN;
                                if (selected_ch_item == CHITEM_INFO) {
                                    disp_enable_channel(selected_ch, !display_channels[selected_ch].is_enabled);
                                    disp_info(selected_ch);
                                }
                                else if (selected_ch_item == CHITEM_WAVE) {
                                    LCD_Clear(BLACK);
                                    lock_wave = true;
                                    disp_mode = DISPMODE_CHZOOM;
                                }
                                break;
                            case ((1 << 8) | 'X'):
                                selected_ch = disp_select_box(CH_NONE, selected_ch, false, (selected_ch_item == CHITEM_WAVE));
                                selected_ch_item = CHITEM_NONE;
                                break;
                        }
                        break;
                }
            } break;
            case DISPMODE_CHZOOM: {
                switch (value) {
                    default:
                        break;
                    case ((1 << 8) | 'Y'):
                        lock_wave ^= true;
                        break;
                    case ((1 << 8) | 'X'):
                        lock_wave = false;
                        LCD_Clear(BLACK);
                        disp_info_all();
                        disp_select_box(selected_ch, selected_ch, (selected_ch_item == CHITEM_WAVE), (selected_ch_item == CHITEM_WAVE));
                        disp_mode = DISPMODE_ALL;
                        break;
                }
            } break;
            default:
                break;
        }

        /*switch(selected_ch_item) {
            default:
                selected_ch_item = CHITEM_NONE;
            case CHITEM_NONE:
                break;
            case CHITEM_PIN:
                switch (value) {
                    case 0: // D, >
                        selected_ch_item = CHITEM_FORMAT;
                        break;
                    case 1: // C, <
                        selected_ch_item = CHITEM_MEAS;
                        break;
                }
                break;
            case CHITEM_FORMAT:
                switch (value) {
                    case 0: // D, >
                        selected_ch_item = CHITEM_MEAS;
                        break;
                    case 1: // C, <
                        selected_ch_item = CHITEM_PIN;
                        break;
                }
                break;
            case CHITEM_MEAS:
                switch (value) {
                    case 0: // D, >
                        selected_ch_item = CHITEM_PIN;
                        break;
                    case 1: // C, <
                        selected_ch_item = CHITEM_FORMAT;
                        break;
                }
                break;
        }*/
    }
}

Display_Channel display_channels[4];

void disp_init_channels() {
    for (int i = 0; i < 4; i++) {
        display_channels[i].is_enabled = false;
        display_channels[i].is_analog = false;
        display_channels[i].data_buf0 = NULL;
        display_channels[i].data_buf1 = NULL;
        display_channels[i].pin_num = -1;
    }
}

void disp_init_channel(uint ch_num, bool is_enabled, bool is_analog, void* data_buf0, void* data_buf1, int pin_num) {
    if (ch_num < 0 || ch_num > 3) return;
    display_channels[ch_num].is_enabled = is_enabled;
    display_channels[ch_num].is_analog = is_analog;
    display_channels[ch_num].data_buf0 = data_buf0;
    display_channels[ch_num].data_buf1 = data_buf1;
    display_channels[ch_num].pin_num = pin_num;
}

void disp_enable_channel(uint ch_num, bool is_enabled) {
    if (ch_num < 0 || ch_num > 3 || display_channels[ch_num].data_buf0 == NULL || display_channels[ch_num].data_buf1 == NULL) return;
    
    display_channels[ch_num].is_enabled = is_enabled;

    if (!is_enabled)
        disp_clear_wave(ch_num);
}

u16 disp_get_channel_color(uint ch_num) {
    switch (ch_num) {
        case 0:
            return YELLOW;
        case 1:
            return GREEN;
        case 2:
            return BLUE;
        case 3:
            return MAGENTA;
        default:
            return RED;
    }
}

void disp_clear_wave(uint ch_num) {
    LCD_DrawFillRectangle(41, 10 + ch_num*80, 236, 71 + ch_num*80, BLACK);
}

// v
void disp_wave(uint ch_num, uint cur_buf) {
    if (ch_num < 0 || ch_num > 3 || !display_channels[ch_num].is_enabled) return;

    u16 color = disp_get_channel_color(ch_num);

    disp_clear_wave(ch_num);
    if (display_channels[ch_num].is_analog) {
        int16_t* data_buf = (cur_buf ? display_channels[ch_num].data_buf1 : display_channels[ch_num].data_buf0);
        for (int i = 0; i < 194; i++) {
            LCD_DrawLine(i+41, 10 + ch_num*80 + (61.0/4095)*(4095 - data_buf[i]), i+41+1, 10 + ch_num*80 + (61.0/4095)*(4095 - data_buf[i]), color);
        }
    } else {
        uint32_t* data_buf = lock_wave ? display_channels[ch_num].locked_buf_digital : (cur_buf ? display_channels[ch_num].data_buf1 : display_channels[ch_num].data_buf0);
        for (int i = 0; i < 194; i++) {
            LCD_DrawLine(i+41, 10 + ch_num*80 + 61*(1 - (data_buf[i / 32] >> (i % 32) & 1u)), i+41+1, 10 + ch_num*80 + 61*(1 - (data_buf[(i+1) / 32] >> ((i+1) % 32) & 1u)), color);
        }
    }
}
// ^

float ch_zoom = 1.f, prev_ch_zoom = -1.f;
float ch_scroll = 0.f, prev_ch_scroll = -1.f;

void disp_wave_zoom(uint ch_num, uint cur_buf) {
    if (ch_num < 0 || ch_num > 3 || !display_channels[ch_num].is_enabled) return;
    //if (lock_wave && prev_lock_wave) return;
    //if (ch_scroll < 0) ch_scroll = 0;
    if (lock_wave && !(ch_zoom != prev_ch_zoom || ch_scroll != prev_ch_scroll || !prev_lock_wave)) return;
    //if (!(ch_zoom != prev_ch_zoom || ch_scroll != prev_ch_scroll || (lock_wave && !prev_lock_wave))) return;

    u16 color = disp_get_channel_color(ch_num);

    printf("ch_zoom: %lf, ch_scroll: %lf\n", ch_zoom, ch_scroll);

    LCD_Clear(BLACK);
    if (display_channels[ch_num].is_analog) {
        int16_t* data_buf = lock_wave ? display_channels[ch_num].locked_buf_analog : (cur_buf ? display_channels[ch_num].data_buf1 : display_channels[ch_num].data_buf0);
        for (int i = 0; i < 239; i++) {
            int j = (ch_scroll > 0) ? i * ch_zoom + ch_scroll : i * ch_zoom;
            LCD_DrawLine(i, 32 + (255.0/4095)*(4095 - data_buf[j]), i+1, 32 + (255.0/4095)*(4095 - data_buf[j]), color);
        }
    } else {
        int* data_buf = lock_wave ? display_channels[ch_num].locked_buf_digital : (cur_buf ? display_channels[ch_num].data_buf1 : display_channels[ch_num].data_buf0);
        for (int i = 0; i < 239; i++) {
            int j = (ch_scroll > 0) ? i * ch_zoom + ch_scroll : i * ch_zoom;
            LCD_DrawLine(i, 32 + 255*(1 - (data_buf[j / 32] >> (j % 32) & 1u)), i+1, 32 + 255*(1 - (data_buf[(j+1) / 32] >> ((j+1) % 32) & 1u)), color);
        }
    }
}

void disp_axes(uint ch_num) {
    LCD_DrawLine(0, 288, 239, 288, RED);

    //cur_sample_rate
    //32 * BUF_LEN / NUM_SAMPLE_PINS
    //num samples per second per num samples -> hz
    //samples per second per samples
    float scale = cur_sample_rate / (32.f * BUF_LEN / NUM_SAMPLE_PINS);

    float start = ((ch_scroll > 0) ? ch_scroll : 0);
    float end = start + 239.f;
    float start_scaled = start * scale;
    float end_scaled = start_scaled + 239.f * scale / ch_zoom;

    float div_scaled = pow(10, (int)(log10(end_scaled - start_scaled) + 100) - 100 - 1);

    float div = div_scaled / scale;

    float start_cursor = div * ((int)(start / div) + 1);

    float start_cursor_scaled = start_cursor * scale;

    //printf("scale: %f,\nstart: %f,\nend: %f,\nstart_scaled: %f,\nend_scaled: %f,\ndiv_scaled: %f,\ndiv: %f,\nstart_cursor: %f\n\n", scale, start, end, start_scaled, end_scaled, div_scaled, div, start_cursor);

    for (int i = start_cursor - start; i < end - start; i += div) {
        LCD_DrawLine(i, 248, i, 292, RED);
    }

    
    //i * ch_zoom + ch_scroll

    //for (int i = 0; i < 10; i++) {

    //}
    //log(ch_scroll)

    //SAMPLE_RATE_HZ
    //ANALOG_SAMPLES

    //log(ch_zoom)
}

void disp_cursor(uint selected_ch, uint cur_buf) {
    if (lock_wave && !(ch_zoom != prev_ch_zoom || ch_scroll != prev_ch_scroll || !prev_lock_wave)) return;

    LCD_DrawLine(cursor_x, 16, cursor_x, 32+256+16, RED);
    
    char str[40];
    float pos = ((ch_scroll > 0) ? cursor_x * ch_zoom + ch_scroll : cursor_x * ch_zoom);
    
    if (display_channels[selected_ch].is_analog) {
        snprintf(str, sizeof(str), "t=%lfms", 1e3 * pos / ((float)SAMPLE_RATE_HZ / ANALOG_SAMPLES));
    } else {
        snprintf(str, sizeof(str), "t=%lfns", 1e9 * pos / cur_sample_rate / (32.f * BUF_LEN / NUM_SAMPLE_PINS));
    }
    LCD_DrawString(cursor_x, 32+256+8, RED, BLACK, str, 16, 0);

    if (display_channels[selected_ch].is_analog) {
        int16_t* data_buf = lock_wave ? display_channels[selected_ch].locked_buf_analog : (cur_buf ? display_channels[selected_ch].data_buf1 : display_channels[selected_ch].data_buf0);
        snprintf(str, sizeof(str), "V=%lfV", data_buf[(int)pos] * (3.3/4095));
    } else {
        int* data_buf = lock_wave ? display_channels[selected_ch].locked_buf_digital : (cur_buf ? display_channels[selected_ch].data_buf1 : display_channels[selected_ch].data_buf0);
        snprintf(str, sizeof(str), "L=%d", (data_buf[(int)pos / 32] >> ((int)pos % 32)) & 1u);
    }
    LCD_DrawString(cursor_x, 8, RED, BLACK, str, 16, 0);

    prev_ch_zoom = ch_zoom;
    prev_ch_scroll = ch_scroll;
}

void disp_info(uint ch_num) {
    if (ch_num < 0 || ch_num > 3) return;

    u16 color = disp_get_channel_color(ch_num);

    LCD_DrawFillRectangle(3, 3 + ch_num*80, 34, 12 + ch_num*80, display_channels[ch_num].is_enabled ? color : BLACK);
    char msg[5];

    if (display_channels[ch_num].pin_num == -1) {
        LCD_DrawString(3, 14 + ch_num*80, color, BLACK, "PXX", 16, 0);
        return;
    }
    snprintf(msg, sizeof(msg), "P%d", display_channels[ch_num].pin_num);
    LCD_DrawString(3, 14 + ch_num*80, color, BLACK, msg, 16, 0);
    
    snprintf(msg, sizeof(msg), display_channels[ch_num].is_analog ? "ANA" : "DIG");
    LCD_DrawString(3, 30 + ch_num*80, color, BLACK, msg, 16, 0);
    
    /*snprintf(msg, sizeof(msg), "");
    LCD_DrawString(3, 46 + ch_num*80, color, BLACK, msg, 16, 0);*/
    
    /*snprintf(msg, sizeof(msg), "");
    LCD_DrawString(3, 62 + ch_num*80, color, BLACK, msg, 16, 0);*/
}

void disp_info_all() {
    for (uint ch_num = 0; ch_num < 4; ch_num++) {
        disp_info(ch_num);
    }
}

int disp_select_box(int new_ch_num, int old_ch_num, bool is_wave, bool was_wave) {
    if (old_ch_num > -1 && old_ch_num < 4) {
        if (was_wave)
            LCD_DrawRectangle(38, old_ch_num*80, 239, 79 + old_ch_num*80, BLACK);
        else
            LCD_DrawRectangle(0, old_ch_num*80, 37, 79 + old_ch_num*80, BLACK);
    }

    if (new_ch_num > -1 && new_ch_num < 4) {
        u16 color = disp_get_channel_color(new_ch_num);
        if (is_wave)
            LCD_DrawRectangle(38, new_ch_num*80, 239, 79 + new_ch_num*80, color);
        else
            LCD_DrawRectangle(0, new_ch_num*80, 37, 79 + new_ch_num*80, color);
    }

    return new_ch_num;
}

void disp_waves_all(uint cur_buf) {
    for (uint ch_num = 0; ch_num < 4; ch_num++) {
        disp_wave(ch_num, cur_buf);
    }
}

void disp_waves(int cur_buf) {
    for (int i = 0; i < 4; i++) {
        u16 c = disp_get_channel_color(i);
        LCD_DrawFillRectangle(0, 56 + i * 80, 239, 79 + i * 80, c);

        char msg[20];
        snprintf(msg, sizeof(msg), "P%d [%c]", display_channels[i].pin_num, display_channels[i].is_analog ? 'A' : 'D');
        LCD_DrawString(4, 60 + i * 80, BLACK, c, msg, 16, 0);

        if (!display_channels[i].is_enabled) continue;
    }
}

void disp_draw_channels(int cur_buf) {
    for (int i = 0; i < 4; i++) {
        if (!display_channels[i].is_enabled) continue;

        LCD_DrawFillRectangle(0, i * LCD_H / 4, LCD_W, i * LCD_H / 4 + LCD_H / 8 + 2 * LCD_H / 16, BLACK);

        u16 c = get_ch_color(i);

        //uint display_len = (32 * len < LCD_W) ? 32 * len : LCD_W;

        if (display_channels[i].is_analog) {
            /*for (int i = 0; i < display_len - 1; i++) {
                LCD_DrawLine(i, ch_num * LCD_H / 4 + 3 * LCD_H / 32 + (1 - (samples[i / 32] >> (i % 32) & 1u)) * LCD_H / 8, i+1, ch_num * LCD_H / 4 + 3 * LCD_H / 32 + (1 - (samples[(i+1) / 32] >> ((i+1) % 32) & 1u)) * LCD_H / 8, c);
            }*/
        } else {
            for (int j = 0; j < LCD_W - 1; j++) {
                LCD_DrawLine(j, 8 + i * 80 + (1 - (((cur_buf ? (int*)display_channels[i].data_buf1 : (int*)display_channels[i].data_buf0))[j / 32] >> (j % 32) & 1u)) * LCD_H / 8, j+1, 8 + i * 80 + (1 - (((cur_buf ? (int*)display_channels[i].data_buf1 : (int*)display_channels[i].data_buf0))[(j+1) / 32] >> ((j+1) % 32) & 1u)) * 39, c);
            }
        }
    }
}

void disp_channel_info(uint ch_num, uint pin_num, bool isAnalog) {
    LCD_DrawFillRectangle(0, ch_num * LCD_H / 4, LCD_W, ch_num * LCD_H / 4 + LCD_H / 16, BLACK);

    u16 c = get_ch_color(ch_num);
    char msg[20];
    snprintf(msg, sizeof(msg), "P%d [%c]", pin_num, isAnalog ? 'A' : 'D');
    LCD_DrawString(4, ch_num * LCD_H / 4 + 4, c, BLACK, msg, 16, 0);
}

void disp_select_box2(uint ch_num, bool clear) {
    if (ch_num < 0 || ch_num > 3) return;

    u16 c = clear ? BLACK : get_ch_color(ch_num);
    LCD_DrawRectangle(0, ch_num * LCD_H / 4, LCD_W, ch_num *LCD_H / 4 + LCD_H / 4, c);
}