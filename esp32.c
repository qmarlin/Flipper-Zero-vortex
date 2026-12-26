#include "vortex.h"

static FuriHalSerialHandle* serial = NULL;
static char rx_buf[2048];
static size_t rx_len = 0;

static void rx_cb(FuriHalSerialHandle* handle, FuriHalSerialRxEvent event, void* context) {
    (void)context;
    if(event == FuriHalSerialRxEventData) {
        uint8_t b = furi_hal_serial_async_rx(handle);
        if(rx_len < sizeof(rx_buf) - 1) rx_buf[rx_len++] = (char)b;
    }
}

void esp32_init(void) {
    if(serial) return;
    serial = furi_hal_serial_control_acquire(VORTEX_UART_CH);
    furi_check(serial);
    furi_hal_serial_init(serial, VORTEX_UART_BAUD);
    furi_hal_serial_async_rx_start(serial, rx_cb, NULL, false);
}

void esp32_deinit(void) {
    if(!serial) return;
    furi_hal_serial_async_rx_stop(serial);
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

/* Lightweight presence check — sends help, waits 300ms,
 * returns true if any bytes came back. */
bool esp32_ping(void) {
    if(!serial) esp32_init();
    esp32_rx_clear();
    esp32_send("help");
    furi_delay_ms(300);
    return rx_len > 0;
}

void esp32_rx_clear(void) { rx_len = 0; }

size_t esp32_rx_read(char* out, size_t max) {
    size_t n = rx_len < (max - 1) ? rx_len : (max - 1);
    memcpy(out, rx_buf, n);
    out[n] = 0;
    return n;
}
