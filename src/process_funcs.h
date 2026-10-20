double calc_digital_period(uint32_t reg)
{
    uint32_t rising_edge = 0u;
    uint32_t leading_index = 0u;
    static uint64_t time0 = 0u, time1 = 0u;
    float period = 0;

    rising_edge = reg & ~(reg >> 1);

    if (rising_edge) {
        leading_index = 8 * sizeof(rising_edge) - 1 - __builtin_clz(rising_edge);
        time1 = time0;
        time0 = timer_hw->timerawl - leading_index * SAMPLE_TIME_US;
        rising_edge ^= 1 << leading_index;
        if (rising_edge) {
            leading_index = 8 * sizeof(rising_edge) - 1 - __builtin_clz(rising_edge);
            time1 = time0;
            time0 = timer_hw->timerawl - leading_index * SAMPLE_TIME_US;
        }

        period = (time0 - time1) / 1000000.f;
    }

    return period;
}

double calc_digital_freq(uint32_t reg) {
    return 1. / calc_period(reg);
}

double calc_digital_freq_from_period(double period) {
    return 1. / period;
}

//////////////////////////////////////////////////////////////////////////////

int get_analog_max_index(uint16_t* data, int len) {
    int max_index = 0;
    for (int i = 1; i < len; i++) {
        if (data[i] > data[max_index])
            max_index = i; 
    }
    return max_index;
}

int get_analog_min_index(uint16_t* data, int len) {
    int min_index = 0;
    for (int i = 1; i < len; i++) {
        if (data[i] < data[min_index])
            min_index = i; 
    }
    return min_index;
}

int get_analog_p2p(uint16_t* data, int len) {
    return data[get_analog_max_index(data, len)] - data[get_analog_min_index(data, len)];
}