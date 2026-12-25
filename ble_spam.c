#include "vortex.h"

void ble_spam_start(const char* attack) {
    /* Marauder CLI: blespam <attack>
     * attacks: -apple, -google, -samsung, -microsoft, -all, -nameflood
     * The command blocks until stopped; send on a worker or accept the
     * app freezing the UI while the spam runs.
     */
    esp32_send(attack);
}

void ble_spam_stop(void) {
    esp32_send("stop");
}
