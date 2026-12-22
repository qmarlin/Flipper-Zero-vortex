#include "vortex.h"

static FuriHalSerialHandle* serial = NULL;

void esp32_init(void) {
    if(serial) return;

    serial = furi_hal_serial_control_acquire(VORTEX_UART_CH);
    furi_check(serial);
    furi_hal_serial_init(serial, VORTEX_UART_BAUD);
}

void esp32_deinit(void) {
    if(!serial) return;
    furi_hal_serial_deinit(serial);
    furi_hal_serial_control_release(serial);
    serial = NULL;
}

void esp32_send(const char* cmd) {
    if(!serial) esp32_init();

    furi_hal_serial_tx(serial, (uint8_t*)cmd, strlen(cmd));
    furi_hal_serial_tx(serial, (uint8_t*)"\r\n", 2);
}

bool esp32_link_test(void) {
    if(!serial) esp32_init();

    esp32_send("help");
    furi_delay_ms(400);
    return serial != NULL;
}
