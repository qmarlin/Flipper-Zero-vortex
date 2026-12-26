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
#include <lib/subghz/devices/devices.h>
#include <applications/drivers/subghz/cc1101_ext/cc1101_ext_interconnect.h>

#define NRF24_CE_PIN  &gpio_ext_pb2
#define NRF24_CSN_PIN &gpio_ext_pa4
#define VORTEX_UART_CH   (FuriHalSerialIdUsart)
#define VORTEX_UART_BAUD 115200

typedef enum {
    NrfModeCw, NrfModeBleAdv, NrfModeBleReact, NrfModeBleFull,
    NrfModeWifi1, NrfModeWifi6, NrfModeWifi11, NrfModeWifiAll,
    NrfModeAll, NrfModeHidDisrupt,
} NrfMode;

typedef enum {
    CcModeOokCarrier = 0, CcModeOok2k, CcModeOok650,
    CcMode2Fsk2k, CcMode2Fsk47k, CcMode2Fsk650,
    CcModeMsk, CcModeGfsk, CcModeSine, CcModeWhiteNoise,
    CcModeChirp, CcModeSquare, CcModePulse, CcModeRandom,
    CcModeCount,
} CcMode;

/* NRF24 */
void nrf24_init(void);
void nrf24_deinit(void);
bool nrf24_present(void);
void nrf24_carrier(uint8_t ch);
void nrf24_stop(void);
void nrf24_run(NrfMode mode, uint32_t seconds);
void nrf24_scan(int8_t* out, size_t n);
void nrf24_hid_target(uint32_t seconds);
void nrf24_request_stop(void);
void nrf24_clear_stop(void);
void nrf24_dump_regs(char* out, size_t out_size);

/* CC1101 */
bool cc1101_init(void);
void cc1101_deinit(void);
void cc1101_set_frequency(uint32_t hz);
void cc1101_jam(CcMode mode, uint32_t seconds);
void cc1101_jam_sweep(uint32_t s, uint32_t e, uint32_t step, uint32_t sec);
void cc1101_listen(uint32_t seconds);
void cc1101_sweep(void);
void cc1101_cell_scan(char* out, size_t out_size);
void cc1101_request_stop(void);
void cc1101_clear_stop(void);
uint32_t cc1101_last_pulses(void);
uint32_t cc1101_last_max_us(void);
void cc1101_dump_regs(char* out, size_t out_size);
float cc1101_get_rssi(void);

/* ESP32 */
void esp32_init(void);
void esp32_deinit(void);
void esp32_send(const char* cmd);
bool esp32_link_test(void);
bool esp32_ping(void);
void esp32_rx_clear(void);
size_t esp32_rx_read(char* out, size_t max);

/* BLE spam */
void ble_spam_start(const char* type);
void ble_spam_stop(void);

/* Tests */
void tests_nrf(char* out, size_t out_size);
void tests_cc(char* out, size_t out_size);
void tests_esp(char* out, size_t out_size);

/* WiFi helper */
void wifi_scan_aps(char* out, size_t out_size);
float rssi_to_distance(int rssi, int tx_power_dbm, float path_loss_exp);
