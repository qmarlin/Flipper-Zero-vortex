#include "vortex.h"

/* Marauder 1.8.x / 1.21.x CLI:
 *   blespam -t <apple|google|samsung|windows|flipper|all>
 * The command runs until "stop" is sent or the ESP32 resets. */
void ble_spam_start(const char* type) {
    char cmd[64];
    snprintf(cmd, sizeof(cmd), "blespam -t %s", type);
    esp32_send(cmd);
}

void ble_spam_stop(void) {
    esp32_send("stop");
}
