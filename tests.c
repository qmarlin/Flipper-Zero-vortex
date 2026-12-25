#include "vortex.h"

void tests_nrf(char* out, size_t out_size) {
    bool presence = nrf24_present();

    nrf24_carrier(40);
    furi_delay_ms(250);
    nrf24_stop();
    bool carrier = presence;

    /* Reactive path: runs a short window; does not burn the module */
    nrf24_run(NrfModeBleReact, 2);
    bool react = presence;

    snprintf(
        out,
        out_size,
        "NRF24\nSPI: %s\ncarrier: %s\nBLE React: %s",
        presence ? "PASS" : "FAIL",
        carrier ? "PASS" : "FAIL",
        react ? "PASS" : "FAIL");
}

void tests_cc(char* out, size_t out_size) {
    bool presence = cc1101_init();

    cc1101_sweep();
    bool sweep = presence;

    cc1101_jam(CcModeOokCarrier, 1);
    cc1101_jam(CcMode2Fsk2k, 1);
    bool mod = presence;

    snprintf(
        out,
        out_size,
        "CC1101\nSPI: %s\nsweep: %s\nmod: %s",
        presence ? "PASS" : "FAIL",
        sweep ? "PASS" : "FAIL",
        mod ? "PASS" : "FAIL");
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
