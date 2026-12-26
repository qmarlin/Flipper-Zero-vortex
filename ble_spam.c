#include "vortex.h"

void ble_spam_start(const char* type) {
    char cmd[64];
    snprintf(cmd, sizeof(cmd), "blespam -t %s", type);
    esp32_send(cmd);
}

void ble_spam_stop(void) {
    esp32_send("stop");
}
