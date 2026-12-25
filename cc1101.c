#include "vortex.h"

static bool cc_inited = false;
static volatile bool cc_running = false;
static CcMode cc_mode = CcModeOokCarrier;
static uint32_t cc_phase = 0;
static volatile uint32_t cc_pulses = 0;
static volatile uint32_t cc_max_us = 0;
static uint32_t cc_freq = 433920000;

static const uint8_t cc_patable[8] = {0xC0, 0xC0, 0xC0, 0xC0, 0xC0, 0xC0, 0xC0, 0xC0};

static LevelDuration cc_tx_cb(void* context) {
    (void)context;
    if(!cc_running) return level_duration_reset();

    switch(cc_mode) {
    case CcModeOokCarrier:
        /* Always-on OOK carrier: swamps OOK receivers expecting gaps */
        return level_duration_make(true, 2000);

    case CcModeOok2k:
        cc_phase ^= 1;
        return level_duration_make(cc_phase, 500);

    case CcMode2Fsk2k:
        cc_phase ^= 1;
        return level_duration_make(cc_phase, 210);

    case CcMode2Fsk650:
        cc_phase ^= 1;
        return level_duration_make(cc_phase, 770);
    }

    return level_duration_reset();
}

static void cc_rx_cb(bool level, uint32_t duration, void* context) {
    (void)level;
    (void)context;
    cc_pulses++;
    if(duration > cc_max_us) cc_max_us = duration;
}

bool cc1101_init(void) {
    if(cc_inited) return true;

    if(!subghz_device_cc1101_ext_alloc()) return false;
    if(!subghz_device_cc1101_ext_is_connect()) {
        subghz_device_cc1101_ext_free();
        return false;
    }

    subghz_device_cc1101_ext_idle();
    subghz_device_cc1101_ext_set_frequency(cc_freq);
    subghz_device_cc1101_ext_load_patable(cc_patable);

    cc_inited = true;
    return true;
}

void cc1101_deinit(void) {
    if(!cc_inited) return;
    subghz_device_cc1101_ext_stop_async_tx();
    subghz_device_cc1101_ext_stop_async_rx();
    subghz_device_cc1101_ext_sleep();
    subghz_device_cc1101_ext_free();
    cc_inited = false;
}

void cc1101_set_frequency(uint32_t hz) {
    if(!cc_inited) cc1101_init();
    cc_freq = subghz_device_cc1101_ext_set_frequency(hz);
}

void cc1101_jam(CcMode mode, uint32_t seconds) {
    if(!cc_inited && !cc1101_init()) return;

    cc_mode = mode;
    cc_running = true;
    cc_phase = 0;

    subghz_device_cc1101_ext_idle();
    subghz_device_cc1101_ext_set_frequency(cc_freq);
    subghz_device_cc1101_ext_load_patable(cc_patable);

    if(!subghz_device_cc1101_ext_start_async_tx(cc_tx_cb, NULL)) {
        cc_running = false;
        return;
    }

    furi_delay_ms(seconds * 1000);

    cc_running = false;
    subghz_device_cc1101_ext_stop_async_tx();
    subghz_device_cc1101_ext_idle();
}

void cc1101_listen(uint32_t seconds) {
    if(!cc_inited && !cc1101_init()) return;

    cc_pulses = 0;
    cc_max_us = 0;
    subghz_device_cc1101_ext_idle();
    subghz_device_cc1101_ext_set_frequency(cc_freq);
    subghz_device_cc1101_ext_start_async_rx(cc_rx_cb, NULL);

    furi_delay_ms(seconds * 1000);

    subghz_device_cc1101_ext_stop_async_rx();
}

void cc1101_sweep(void) {
    if(!cc_inited && !cc1101_init()) return;

    static const uint32_t freqs[] = {
        315000000, 433920000, 868350000, 915000000,
    };

    for(size_t i = 0; i < 4; i++) {
        subghz_device_cc1101_ext_idle();
        subghz_device_cc1101_ext_set_frequency(freqs[i]);
        subghz_device_cc1101_ext_rx();
        furi_delay_ms(150);
        (void)subghz_device_cc1101_ext_get_rssi();
    }

    subghz_device_cc1101_ext_idle();
}

uint32_t cc1101_last_pulses(void) {
    return cc_pulses;
}

uint32_t cc1101_last_max_us(void) {
    return cc_max_us;
}

/* cc1101.c addition */
void cc1101_jam_mode(int mode, uint32_t seconds) {
    if(!cc_inited && !cc1101_init()) return;

    static const uint32_t dwell_us[14] = {
        2000, 500, 210, 770, 400, 400,
        300, 250, 180, 150, 120, 100, 80, 60
    };

    cc_mode = (CcMode)mode;
    cc_running = true;
    cc_phase = 0;

    subghz_device_cc1101_ext_idle();
    subghz_device_cc1101_ext_set_frequency(cc_freq);
    subghz_device_cc1101_ext_load_patable(cc_patable);

    if(!subghz_device_cc1101_ext_start_async_tx(cc_tx_cb, NULL)) {
        cc_running = false;
        return;
    }

    furi_delay_ms(seconds * 1000);

    cc_running = false;
    subghz_device_cc1101_ext_stop_async_tx();
    subghz_device_cc1101_ext_idle();
}

void cc1101_jam_sweep_band(uint32_t start_hz, uint32_t end_hz,
                           uint32_t step_hz, uint32_t seconds) {
    if(!cc_inited && !cc1101_init()) return;

    uint32_t end = furi_get_tick() + furi_ms_to_ticks(seconds * 1000);
    uint32_t f = start_hz;

    cc_running = true;
    cc_mode = CcModeOokCarrier;

    while(furi_get_tick() < end) {
        cc_freq = subghz_device_cc1101_ext_set_frequency(f);
        furi_delay_ms(50);
        f += step_hz;
        if(f > end_hz) f = start_hz;
    }

    cc_running = false;
    subghz_device_cc1101_ext_stop_async_tx();
    subghz_device_cc1101_ext_idle();
}
