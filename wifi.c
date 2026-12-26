#include "vortex.h"

/* Log-distance path loss: d = d0 * 10^((PL(d0) - PL(d)) / (10*n))
 * d0 = 1m, Tx power assumed -40 dBm at AP, n = 3.0 (urban). */
float rssi_to_distance(int rssi, int tx_power_dbm, float path_loss_exp) {
    if(rssi >= 0) return 0.0f;
    float pl_d0 = -40.0f; /* reference PL at 1m */
    float pl_d = (float)tx_power_dbm - (float)rssi;
    float exponent = (pl_d0 - pl_d) / (10.0f * path_loss_exp);
    /* clamp to avoid huge/negative results */
    if(exponent > 4.0f) exponent = 4.0f;
    if(exponent < -2.0f) exponent = -2.0f;
    float d = 1.0f;
    for(int i = 0; i < (int)(exponent * 10); i++) d *= 1.259f; /* 10^0.1 per step */
    return d;
}

/* Parse Marauder scanap output. Marauder prints lines like:
 * "  0  SSID  BSSID  CH  RSSI  SEC"
 * This is a best-effort parser — the exact column layout varies by firmware. */
void wifi_scan_aps(char* out, size_t out_size) {
    esp32_rx_clear();
    esp32_send("scanap");
    furi_delay_ms(3000);

    char rx[1024];
    size_t n = esp32_rx_read(rx, sizeof(rx));
    if(n == 0) {
        snprintf(out, out_size, "No response from ESP32.\nCheck UART and Marauder firmware.");
        return;
    }

    /* Copy the raw response, capped, into the output buffer. */
    snprintf(out, out_size, "%s", rx);
}
