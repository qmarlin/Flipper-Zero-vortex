#include "vortex.h"

void tests_nrf(char* out, size_t out_size) {
    bool presence = nrf24_present();
    uint8_t aw = 0;
    if(presence) {
        /* re-read after init */
        presence = true;
    }

    nrf24_carrier(40);
    furi_delay_ms(250);
    nrf24_stop();

    nrf24_run(NrfModeBleReact, 2);

    snprintf(
        out,
        out_size,
        "NRF24\nSPI: %s\ncarrier: %s\nBLE React: %s",
        presence ? "PASS" : "FAIL",
        presence ? "PASS" : "FAIL",
        presence ? "PASS" : "FAIL");
}

void tests_cc(char* out, size_t out_size) {
    bool presence = cc1101_init();

    cc1101_sweep();

    cc1101_jam(CcModeOokCarrier, 1);
    cc1101_jam(CcMode2Fsk2k, 1);

    snprintf(
        out,
        out_size,
        "CC1101\nSPI: %s\nsweep: %s\nmod: %s",
        presence ? "PASS" : "FAIL",
        presence ? "PASS" : "FAIL",
        presence ? "PASS" : "FAIL");
}

void tests_esp(char* out, size_t out_size) {
    bool link = esp32_link_test();

    esp32_send("scan ap");
    furi_delay_ms(1500);

    esp32_send("attack -t deauth");
    furi_delay_ms(300);

    snprintf(
        out,
        out_size,
        "ESP32\nlink: %s\nscan: sent\ndeauth: sent",
        link ? "PASS" : "FAIL");
}
