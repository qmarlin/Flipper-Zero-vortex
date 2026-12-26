#include "vortex.h"

static bool cc_inited = false;
static const SubGhzDevice* cc_device = NULL;
static volatile bool cc_running = false;
static volatile bool cc_stop = false;
static CcMode cc_mode = CcModeOokCarrier;
static uint32_t cc_phase = 0;
static uint32_t cc_rand = 0x12345678;
static volatile uint32_t cc_pulses = 0;
static volatile uint32_t cc_max_us = 0;
static uint32_t cc_freq = 433920000;

void cc1101_request_stop(void) { cc_stop = true; }
void cc1101_clear_stop(void)   { cc_stop = false; }

static uint32_t cc_next_rand(void) {
    cc_rand ^= cc_rand << 13;
    cc_rand ^= cc_rand >> 17;
    cc_rand ^= cc_rand << 5;
    return cc_rand;
}

static FuriHalSubGhzPreset cc_preset_for(CcMode mode) {
    switch(mode) {
    case CcMode2Fsk2k:
    case CcMode2Fsk47k:
    case CcMode2Fsk650:
    case CcModeMsk:
    case CcModeGfsk:
        return FuriHalSubGhzPreset2FSKDev238Async;
    default:
        return FuriHalSubGhzPresetOok650Async;
    }
}

static LevelDuration cc_tx_cb(void* context) {
    (void)context;
    if(!cc_running) return level_duration_reset();
    switch(cc_mode) {
    case CcModeOokCarrier: return level_duration_make(true, 2000);
    case CcModeOok2k: cc_phase ^= 1; return level_duration_make(cc_phase, 500);
    case CcModeOok650: cc_phase ^= 1; return level_duration_make(cc_phase, 770);
    case CcMode2Fsk2k: cc_phase ^= 1; return level_duration_make(cc_phase, 210);
    case CcMode2Fsk47k: cc_phase ^= 1; return level_duration_make(cc_phase, 21);
    case CcMode2Fsk650: cc_phase ^= 1; return level_duration_make(cc_phase, 770);
    case CcModeMsk: cc_phase ^= 1; return level_duration_make(cc_phase, 250);
    case CcModeGfsk: cc_phase ^= 1; return level_duration_make(cc_phase, 320);
    case CcModeSine: cc_phase = (cc_phase + 1) % 16; return level_duration_make(cc_phase < 8, 160);
    case CcModeWhiteNoise: return level_duration_make(cc_next_rand() & 1, 150);
    case CcModeChirp: cc_phase = (cc_phase + 1) % 10; return level_duration_make(cc_phase < 5, 90 + cc_phase * 40);
    case CcModeSquare: cc_phase ^= 1; return level_duration_make(cc_phase, 1000);
    case CcModePulse: cc_phase ^= 1; return level_duration_make(cc_phase, cc_phase ? 120 : 1800);
    case CcModeRandom: return level_duration_make(cc_next_rand() & 1, (cc_next_rand() % 400) + 80);
    default: return level_duration_reset();
    }
}

static void cc_rx_cb(bool level, uint32_t duration, void* context) {
    (void)level; (void)context;
    cc_pulses++;
    if(duration > cc_max_us) cc_max_us = duration;
}

static void cc_rx_dummy_cb(bool level, uint32_t duration, void* context) {
    (void)level; (void)duration; (void)context;
}

bool cc1101_init(void) {
    if(cc_inited) return true;
    subghz_devices_init();
    cc_device = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_EXT_NAME);
    if(!cc_device) { subghz_devices_deinit(); return false; }
    subghz_devices_begin(cc_device);
    subghz_devices_load_preset(cc_device, FuriHalSubGhzPresetOok650Async, NULL);
    subghz_devices_set_frequency(cc_device, cc_freq);
    subghz_devices_idle(cc_device);
    cc_inited = true;
    return true;
}

void cc1101_deinit(void) {
    if(!cc_inited) return;
    subghz_devices_stop_async_tx(cc_device);
    subghz_devices_stop_async_rx(cc_device);
    subghz_devices_sleep(cc_device);
    subghz_devices_deinit();
    cc_device = NULL;
    cc_inited = false;
}

void cc1101_set_frequency(uint32_t hz) {
    if(!cc_inited) cc1101_init();
    subghz_devices_set_frequency(cc_device, hz);
    cc_freq = hz;
}

float cc1101_get_rssi(void) {
    if(!cc_inited) return -127.0f;
    return subghz_devices_get_rssi(cc_device);
}

void cc1101_jam(CcMode mode, uint32_t seconds) {
    if(!cc_inited && !cc1101_init()) return;
    cc_mode = mode;
    cc_running = true;
    cc_phase = 0;
    subghz_devices_idle(cc_device);
    subghz_devices_load_preset(cc_device, cc_preset_for(mode), NULL);
    subghz_devices_set_frequency(cc_device, cc_freq);
    if(!subghz_devices_start_async_tx(cc_device, cc_tx_cb, NULL)) {
        cc_running = false;
        return;
    }
    uint32_t end = furi_get_tick() + furi_ms_to_ticks(seconds * 1000);
    while(furi_get_tick() < end && !cc_stop) furi_delay_ms(50);
    cc_running = false;
    subghz_devices_stop_async_tx(cc_device);
    subghz_devices_idle(cc_device);
}

void cc1101_jam_sweep(uint32_t start_hz, uint32_t end_hz,
                      uint32_t step_hz, uint32_t seconds) {
    if(!cc_inited && !cc1101_init()) return;
    uint32_t end = furi_get_tick() + furi_ms_to_ticks(seconds * 1000);
    uint32_t f = start_hz;
    cc_running = true;
    cc_mode = CcModeOokCarrier;
    subghz_devices_idle(cc_device);
    subghz_devices_load_preset(cc_device, FuriHalSubGhzPresetOok650Async, NULL);
    subghz_devices_set_frequency(cc_device, f);
    if(!subghz_devices_start_async_tx(cc_device, cc_tx_cb, NULL)) {
        cc_running = false;
        return;
    }
    while(furi_get_tick() < end && !cc_stop) {
        subghz_devices_set_frequency(cc_device, f);
        furi_delay_ms(50);
        f += step_hz;
        if(f > end_hz) f = start_hz;
    }
    cc_running = false;
    subghz_devices_stop_async_tx(cc_device);
    subghz_devices_idle(cc_device);
}

void cc1101_listen(uint32_t seconds) {
    if(!cc_inited && !cc1101_init()) return;
    cc_pulses = 0;
    cc_max_us = 0;
    subghz_devices_idle(cc_device);
    subghz_devices_load_preset(cc_device, FuriHalSubGhzPresetOok650Async, NULL);
    subghz_devices_set_frequency(cc_device, cc_freq);
    subghz_devices_start_async_rx(cc_device, cc_rx_cb, NULL);
    uint32_t end = furi_get_tick() + furi_ms_to_ticks(seconds * 1000);
    while(furi_get_tick() < end && !cc_stop) furi_delay_ms(50);
    subghz_devices_stop_async_rx(cc_device);
}

void cc1101_sweep(void) {
    if(!cc_inited && !cc1101_init()) return;
    static const uint32_t freqs[] = {315000000, 433920000, 868350000, 915000000};
    subghz_devices_load_preset(cc_device, FuriHalSubGhzPresetOok650Async, NULL);
    for(size_t i = 0; i < 4 && !cc_stop; i++) {
        subghz_devices_idle(cc_device);
        subghz_devices_set_frequency(cc_device, freqs[i]);
        subghz_devices_start_async_rx(cc_device, cc_rx_dummy_cb, NULL);
        furi_delay_ms(150);
        (void)subghz_devices_get_rssi(cc_device);
        subghz_devices_stop_async_rx(cc_device);
    }
    subghz_devices_idle(cc_device);
}

void cc1101_cell_scan(char* out, size_t out_size) {
    if(!cc_inited && !cc1101_init()) {
        snprintf(out, out_size, "CELL SCAN\nCC1101 not found.");
        return;
    }
    static const uint32_t cell_edges[] = {869000000, 880000000, 925000000};
    int best = -128;
    uint32_t best_f = 0;
    subghz_devices_load_preset(cc_device, FuriHalSubGhzPresetOok650Async, NULL);
    for(size_t i = 0; i < 3 && !cc_stop; i++) {
        subghz_devices_idle(cc_device);
        subghz_devices_set_frequency(cc_device, cell_edges[i]);
        subghz_devices_start_async_rx(cc_device, cc_rx_dummy_cb, NULL);
        furi_delay_ms(200);
        int rssi = subghz_devices_get_rssi(cc_device);
        subghz_devices_stop_async_rx(cc_device);
        if(rssi > best) { best = rssi; best_f = cell_edges[i]; }
    }
    subghz_devices_idle(cc_device);
    unsigned long mhz = (unsigned long)(best_f / 1000000);
    unsigned long khz = (unsigned long)((best_f % 1000000) / 1000);
    snprintf(out, out_size,
        "CELL SCAN (detect only)\npeak %lu.%03lu MHz\nRSSI %d dBm\n"
        "Jamming: hardware cannot\nreach cell bands.",
        mhz, khz, best);
}

void cc1101_dump_regs(char* out, size_t out_size) {
    if(!cc_inited && !cc1101_init()) {
        snprintf(out, out_size, "CC1101 not found.");
        return;
    }
    float rssi = cc1101_get_rssi();
    uint32_t freq = subghz_devices_set_frequency(cc_device, cc_freq);
    unsigned long mhz = (unsigned long)(freq / 1000000);
    unsigned long khz = (unsigned long)((freq % 1000000) / 1000);
    snprintf(out, out_size,
        "CC1101 REGISTERS\n"
        "FREQ : %lu.%03lu MHz\n"
        "RSSI : %.1f dBm\n"
        "STATE: %s\n"
        "SPI  : %s",
        mhz, khz, (double)rssi,
        cc_inited ? "IDLE" : "OFF",
        cc_inited ? "OK" : "FAIL");
}

uint32_t cc1101_last_pulses(void) { return cc_pulses; }
uint32_t cc1101_last_max_us(void) { return cc_max_us; }
