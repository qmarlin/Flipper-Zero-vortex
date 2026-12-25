#pragma once

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_power.h>
#include <furi_hal_spi.h>
#include <furi_hal_serial.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/widget.h>
#include <lib/subghz/devices/cc1101_ext.h>
#include <toolbox/level_duration.h>

#define NRF24_CE_PIN  &gpio_ext_pa6
#define NRF24_CSN_PIN &gpio_ext_pc3

#define VORTEX_UART_CH   (FuriHalSerialIdUsart)
#define VORTEX_UART_BAUD 115200

typedef enum {
    NrfModeCw,
    NrfModeBleAdv,
    NrfModeBleReact,
    NrfModeWifi1,
    NrfModeWifi6,
    NrfModeWifi11,
    NrfModeAll,
} NrfMode;

typedef enum {
    CcModeOokCarrier,
    CcModeOok2k,
    CcMode2Fsk2k,
    CcMode2Fsk650,
} CcMode;

/* NRF24 */
void nrf24_init(void);
void nrf24_deinit(void);
bool nrf24_present(void);
void nrf24_run(NrfMode mode, uint32_t seconds);
void nrf24_scan(int8_t* out, size_t n);
void nrf24_ble_react_run(uint32_t seconds);
void nrf24_carrier(uint8_t channel);
void nrf24_stop(void);

/* CC1101 */
bool cc1101_init(void);
void cc1101_deinit(void);
void cc1101_set_frequency(uint32_t hz);
void cc1101_jam(CcMode mode, uint32_t seconds);
void cc1101_listen(uint32_t seconds);
void cc1101_sweep(void);
uint32_t cc1101_last_pulses(void);
uint32_t cc1101_last_max_us(void);

/* ESP32 Marauder */
void esp32_init(void);
void esp32_deinit(void);
void esp32_send(const char* cmd);
bool esp32_link_test(void);

/* Tests */
void tests_nrf(char* out, size_t out_size);
void tests_cc(char* out, size_t out_size);
void tests_esp(char* out, size_t out_size);

/* BLE spam */
void ble_spam_start(const char* attack);
void ble_spam_stop(void);

/* Extended jammers */
void nrf24_jam_ble_full(uint32_t seconds);
void nrf24_jam_wifi_all(uint32_t seconds);
void cc1101_jam_mode(int mode, uint32_t seconds);
void cc1101_jam_sweep_band(uint32_t start_hz, uint32_t end_hz, uint32_t step_hz, uint32_t seconds);
