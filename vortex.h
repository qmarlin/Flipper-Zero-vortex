#pragma once

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_power.h>
#include <furi_hal_spi.h>
#include <furi_hal_serial.h>
#include <furi_hal_gpio.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/widget.h>
#include <toolbox/level_duration.h>

/* External CC1101: device list + interconnect (current SDK path) */
#include <lib/subghz/devices/devices.h>
#include <applications/drivers/subghz/cc1101_ext/cc1101_ext_interconnect.h>

/* AIO Board V1.4: NRF24 CSN on Flipper pin 4 (A4), CE on pin 6 (B2). */
#define NRF24_CE_PIN  &gpio_ext_pb2
#define NRF24_CSN_PIN &gpio_ext_pa4

#define VORTEX_UART_CH   (FuriHalSerialIdUsart)
#define VORTEX_UART_BAUD 115200

typedef enum {
    NrfModeCw,
    NrfModeBleAdv,
    NrfModeBleReact,
    NrfModeBleFull,
    NrfModeWifi1,
    NrfModeWifi6,
    NrfModeWifi11,
    NrfModeWifiAll,
    NrfModeAll,
    NrfModeHidDisrupt,
} NrfMode;

typedef enum {
    CcModeOokCarrier = 0,
    CcModeOok2k,
    CcModeOok650,
    CcMode2Fsk2k,
    CcMode2Fsk47k,
    CcMode2Fsk650,
    CcModeMsk,
    CcModeGfsk,
    CcModeSine,
    CcModeWhiteNoise,
    CcModeChirp,
    CcModeSquare,
    CcModePulse,
    CcModeRandom,
    CcModeCount,
} CcMode;

/* NRF24 */
void nrf24_init(void);
void nrf24_deinit(void);
bool nrf24_present(void);
void nrf24_carrier(uint8_t channel);
void nrf24_stop(void);
void nrf24_run(NrfMode mode, uint32_t seconds);
void nrf24_scan(int8_t* out, size_t n);
void nrf24_hid_target(uint32_t seconds);
void nrf24_jam_channel(uint8_t ch, uint32_t seconds);

/* CC1101 (uses the low-level cc1101_ext API declared via
 * the interconnect header's dependency chain) */
bool cc1101_init(void);
void cc1101_deinit(void);
void cc1101_set_frequency(uint32_t hz);
void cc1101_jam(CcMode mode, uint32_t seconds);
void cc1101_jam_sweep(uint32_t start_hz, uint32_t end_hz, uint32_t step_hz, uint32_t seconds);
void cc1101_listen(uint32_t seconds);
void cc1101_sweep(void);
void cc1101_cell_scan(char* out, size_t out_size);
uint32_t cc1101_last_pulses(void);
uint32_t cc1101_last_max_us(void);

/* ESP32 Marauder */
void esp32_init(void);
void esp32_deinit(void);
void esp32_send(const char* cmd);
bool esp32_link_test(void);

/* BLE spam */
void ble_spam_start(const char* type);
void ble_spam_stop(void);

/* Tests */
void tests_nrf(char* out, size_t out_size);
void tests_cc(char* out, size_t out_size);
void tests_esp(char* out, size_t out_size);
