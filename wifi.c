#include "vortex.h"

float rssi_to_distance(int rssi, int tx_power_dbm, float path_loss_exp) {
    if(rssi >= 0) return 0.0f;
    float pl_d0 = -40.0f;
    float pl_d = (float)tx_power_dbm - (float)rssi;
    float exponent = (pl_d0 - pl_d) / (10.0f * path_loss_exp);
    if(exponent > 4.0f) exponent = 4.0f;
    if(exponent < -2.0f) exponent = -2.0f;
    float d = 1.0f;
    for(int i = 0; i < (int)(exponent * 10); i++) d *= 1.259f;
    return d;
}

void wifi_scan_aps(char* out, size_t out_size) {
    esp32_rx_clear();
    esp32_send("scanall");
    furi_delay_ms(4000);

    char rx[1024];
    size_t n = esp32_rx_read(rx, sizeof(rx));
    if(n == 0) {
        snprintf(out, out_size,
            "No response from ESP32.\n"
            "Check:\n"
            "1. Switch = ESP32\n"
            "2. 5V on GPIO ON\n"
            "3. Marauder v1.21+\n"
            "4. UART pins 13/14");
        return;
    }

    snprintf(out, out_size, "%s", rx);
}
