#include "vortex.h"

static bool cc_inited = false;
static volatile bool cc_running = false;
static CcMode cc_mode = CcModeOokCarrier;
static uint32_t cc_phase = 0;
static uint32_t cc_rand = 0x12345678;
static volatile uint32_t cc_pulses = 0;
static volatile uint32_t cc_max_us = 0;
static uint32_t cc_freq = 433920000;

static const uint8_t cc_patable[8] = {0xC0, 0xC0, 0xC0, 0xC0, 0xC0, 0xC0, 0xC0, 0xC0};

static uint32_t cc_next_rand(void) {
    cc_rand ^= cc_rand << 13;
    cc_rand ^= cc_rand >> 17;
    cc_rand ^= cc_rand << 5;
    return cc_rand;
}

static LevelDuration cc_tx_cb(void* context) {
    (void)context;
    if(!cc_running) return level_duration_reset();

    switch(cc_mode) {
    case CcModeOokCarrier:      /* 0xFF stream: carrier always on */
        return level_duration_make(true, 2000);

    case CcModeOok2k:           /* 500 µs half-period */
        cc_phase ^= 1;
        return level_duration_make(cc_phase, 500);

    case CcModeOok650:          /* fast OOK */
        cc_phase ^= 1;
        return level_duration_make(cc_phase, 770);

    case CcMode2Fsk2k:          /* 2FSK 2.38 kHz deviation */
        cc_phase ^= 1;
        return level_duration_make(cc_phase, 210);

    case CcMode2Fsk47k:         /* wide deviation */
        cc_phase ^= 1;
        return level_duration_make(cc_phase, 21);

    case CcMode2Fsk650:
        cc_phase ^= 1;
        return level_duration_make(cc_phase, 770);

    case CcModeMsk:             /* minimum shift: tight alternating */
        cc_phase ^= 1;
        return level_duration_make(cc_phase, 250);

    case CcModeGfsk:
        cc_phase ^= 1;
        return level_duration_make(cc_phase, 320);

    case CcModeSine:            /* triangular-ish sine approximation */
        cc_phase = (cc_phase + 1) % 16;
        return level_duration_make(cc_phase < 8, 160);

    case CcModeWhiteNoise:      /* pseudo-random OOK pattern */
        return level_duration_make(cc_next_rand() & 1, 150);

    case CcModeChirp:           /* swept pulse train */
        cc_phase = (cc_phase + 1) % 10;
        return level_duration_make(cc_phase < 5, 90 + cc_phase * 40);

    case CcModeSquare:
        cc_phase ^= 1;
        return level_duration_make(cc_phase, 1000);

    case CcModePulse:           /* short pulses with long gaps */
        cc_phase ^= 1;
        return level_duration_make(cc_phase, cc_phase ? 120 : 1800);

    case CcModeRandom:
        return level_duration_make(cc_next_rand() & 1, (cc_next_rand() % 400) + 80);

    default:
        return level_duration_reset();
    }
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

void cc1101_jam_sweep(uint32_t start_hz, uint32_t end_hz,
                      uint32_t step_hz, uint32_t seconds) {
    if(!cc_inited && !cc1101_init()) return;

    uint32_t end = furi_get_tick() + furi_ms_to_ticks(seconds * 1000);
    uint32_t f = start_hz;

    cc_running = true;
    cc_mode = CcModeOokCarrier;

    if(!subghz_device_cc1101_ext_start_async_tx(cc_tx_cb, NULL)) {
        cc_running = false;
        return;
    }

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

/* Cellular downlinks sit at 869/880/925/960 MHz (GSM 850/900)
 * and 1805–2170 MHz (LTE/UMTS). CC1101 tops out at 928 MHz,
 * so only the low GSM 850/900 downlink edge is inside the synth.
 * This is a detector: it reports RSSI, it does not transmit. */
void cc1101_cell_scan(char* out, size_t out_size) {
    if(!cc_inited && !cc1101_init()) {
        snprintf(out, out_size, "CELL SCAN\nCC1101 not found.");
        return;
    }

    static const uint32_t cell_edges[] = {
        869000000, /* GSM-850 downlink edge */
        880000000, /* GSM-900 downlink edge */
        925000000, /* GSM-900 downlink high edge */
    };

    int best = -128;
    uint32_t best_f = 0;

    for(size_t i = 0; i < 3; i++) {
        subghz_device_cc1101_ext_idle();
        subghz_device_cc1101_ext_set_frequency(cell_edges[i]);
        subghz_device_cc1101_ext_rx();
        furi_delay_ms(200);
        int rssi = subghz_device_cc1101_ext_get_rssi();
        if(rssi > best) {
            best = rssi;
            best_f = cell_edges[i];
        }
    }
    subghz_device_cc1101_ext_idle();

    snprintf(
        out,
        out_size,
        "CELL SCAN (detect only)\npeak %.3f MHz\nRSSI %d dBm\n"
        "Jamming: hardware cannot\nreach cell bands.",
        (double)best_f / 1000000.0,
        best);
}

uint32_t cc1101_last_pulses(void) {
    return cc_pulses;
}

uint32_t cc1101_last_max_us(void) {
    return cc_max_us;
}
