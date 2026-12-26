#include "vortex.h"

#define NRF_REG_CONFIG      0x00
#define NRF_REG_EN_AA       0x01
#define NRF_REG_EN_RXADDR   0x02
#define NRF_REG_SETUP_AW    0x03
#define NRF_REG_SETUP_RETR  0x04
#define NRF_REG_RF_CH       0x05
#define NRF_REG_RF_SETUP    0x06
#define NRF_REG_RPD         0x09
#define NRF_REG_DYNPD       0x1C
#define NRF_REG_FEATURE     0x1D

#define NRF_CMD_R_REGISTER  0x00
#define NRF_CMD_W_REGISTER  0x20
#define NRF_CMD_FLUSH_TX    0xE1
#define NRF_CMD_FLUSH_RX    0xE2

static bool nrf_inited = false;
static volatile bool nrf_stop = false;

void nrf24_request_stop(void) { nrf_stop = true; }
void nrf24_clear_stop(void)   { nrf_stop = false; }

static uint8_t nrf_read_reg(uint8_t reg) {
    uint8_t tx[2] = {NRF_CMD_R_REGISTER | reg, 0};
    uint8_t rx[2] = {0};
    furi_hal_spi_acquire(&furi_hal_spi_bus_handle_external);
    furi_hal_gpio_write(NRF24_CSN_PIN, false);
    furi_hal_spi_bus_trx(&furi_hal_spi_bus_handle_external, tx, rx, 2, 100);
    furi_hal_gpio_write(NRF24_CSN_PIN, true);
    furi_hal_spi_release(&furi_hal_spi_bus_handle_external);
    return rx[1];
}

static void nrf_write_reg(uint8_t reg, uint8_t val) {
    uint8_t tx[2] = {NRF_CMD_W_REGISTER | reg, val};
    uint8_t rx[2] = {0};
    furi_hal_spi_acquire(&furi_hal_spi_bus_handle_external);
    furi_hal_gpio_write(NRF24_CSN_PIN, false);
    furi_hal_spi_bus_trx(&furi_hal_spi_bus_handle_external, tx, rx, 2, 100);
    furi_hal_gpio_write(NRF24_CSN_PIN, true);
    furi_hal_spi_release(&furi_hal_spi_bus_handle_external);
}

static void nrf_cmd(uint8_t cmd) {
    uint8_t tx[1] = {cmd};
    uint8_t rx[1] = {0};
    furi_hal_spi_acquire(&furi_hal_spi_bus_handle_external);
    furi_hal_gpio_write(NRF24_CSN_PIN, false);
    furi_hal_spi_bus_trx(&furi_hal_spi_bus_handle_external, tx, rx, 1, 100);
    furi_hal_gpio_write(NRF24_CSN_PIN, true);
    furi_hal_spi_release(&furi_hal_spi_bus_handle_external);
}

static void nrf_set_channel(uint8_t ch) { nrf_write_reg(NRF_REG_RF_CH, ch & 0x7F); }
static void nrf_set_tx(void) {
    nrf_write_reg(NRF_REG_CONFIG, 0x0E);
    furi_hal_gpio_write(NRF24_CE_PIN, true);
    furi_delay_us(20);
}
static void nrf_set_rx(void) {
    nrf_write_reg(NRF_REG_CONFIG, 0x0F);
    furi_hal_gpio_write(NRF24_CE_PIN, true);
    furi_delay_us(130);
}

void nrf24_init(void) {
    if(nrf_inited) return;
    furi_hal_power_enable_otg();
    furi_hal_gpio_init_simple(NRF24_CE_PIN, GpioModeOutputPushPull);
    furi_hal_gpio_init_simple(NRF24_CSN_PIN, GpioModeOutputPushPull);
    furi_hal_gpio_write(NRF24_CE_PIN, false);
    furi_hal_gpio_write(NRF24_CSN_PIN, true);
    nrf_write_reg(NRF_REG_CONFIG, 0x0E);
    nrf_write_reg(NRF_REG_EN_AA, 0x00);
    nrf_write_reg(NRF_REG_EN_RXADDR, 0x01);
    nrf_write_reg(NRF_REG_SETUP_AW, 0x03);
    nrf_write_reg(NRF_REG_SETUP_RETR, 0x00);
    nrf_write_reg(NRF_REG_RF_SETUP, 0x06);
    nrf_write_reg(NRF_REG_DYNPD, 0x00);
    nrf_write_reg(NRF_REG_FEATURE, 0x00);
    nrf_cmd(NRF_CMD_FLUSH_TX);
    nrf_cmd(NRF_CMD_FLUSH_RX);
    nrf_inited = true;
}

void nrf24_deinit(void) {
    if(!nrf_inited) return;
    furi_hal_gpio_write(NRF24_CE_PIN, false);
    nrf_write_reg(NRF_REG_CONFIG, 0x00);
    furi_hal_power_disable_otg();
    nrf_inited = false;
}

bool nrf24_present(void) {
    if(!nrf_inited) nrf24_init();
    return nrf_read_reg(NRF_REG_SETUP_AW) == 0x03;
}

void nrf24_carrier(uint8_t ch) {
    if(!nrf_inited) nrf24_init();
    nrf_set_channel(ch);
    nrf_write_reg(NRF_REG_RF_SETUP, 0x96);
    nrf_set_tx();
}

void nrf24_stop(void) {
    furi_hal_gpio_write(NRF24_CE_PIN, false);
    nrf_write_reg(NRF_REG_RF_SETUP, 0x06);
    nrf_write_reg(NRF_REG_CONFIG, 0x0C);
}

static void nrf_ble_react_run(uint32_t seconds) {
    const uint8_t ch[3] = {2, 26, 80};
    uint32_t end = furi_get_tick() + furi_ms_to_ticks(seconds * 1000);
    nrf_set_rx();
    while(furi_get_tick() < end && !nrf_stop) {
        for(size_t i = 0; i < 3; i++) {
            if(nrf_stop) break;
            nrf_set_channel(ch[i]);
            nrf_set_rx();
            if(nrf_read_reg(NRF_REG_RPD) & 0x01) {
                nrf_write_reg(NRF_REG_RF_SETUP, 0x96);
                nrf_set_tx();
                furi_delay_ms(35);
                nrf24_stop();
                nrf_set_rx();
            }
        }
    }
    nrf24_stop();
}

void nrf24_run(NrfMode mode, uint32_t seconds) {
    if(!nrf_inited) nrf24_init();
    uint32_t end = furi_get_tick() + furi_ms_to_ticks(seconds * 1000);

    switch(mode) {
    case NrfModeCw:
        nrf24_carrier(40);
        while(furi_get_tick() < end && !nrf_stop) furi_delay_ms(20);
        break;
    case NrfModeBleAdv: {
        const uint8_t ch[3] = {2, 26, 80};
        size_t i = 0;
        while(furi_get_tick() < end && !nrf_stop) {
            nrf24_carrier(ch[i++ % 3]);
            furi_delay_ms(3);
        }
        break;
    }
    case NrfModeBleReact:
        nrf_ble_react_run(seconds);
        return;
    case NrfModeBleFull: {
        const uint8_t ch[3] = {2, 26, 80};
        size_t i = 0;
        while(furi_get_tick() < end && !nrf_stop) {
            nrf24_carrier(ch[i++ % 3]);
            furi_delay_ms(8);
        }
        break;
    }
    case NrfModeWifi1:
        nrf24_carrier(12);
        while(furi_get_tick() < end && !nrf_stop) furi_delay_ms(20);
        break;
    case NrfModeWifi6:
        nrf24_carrier(37);
        while(furi_get_tick() < end && !nrf_stop) furi_delay_ms(20);
        break;
    case NrfModeWifi11:
        nrf24_carrier(62);
        while(furi_get_tick() < end && !nrf_stop) furi_delay_ms(20);
        break;
    case NrfModeWifiAll: {
        uint8_t ch = 0;
        while(furi_get_tick() < end && !nrf_stop) {
            nrf24_carrier(ch);
            ch = (ch + 1) % 13;
            furi_delay_ms(5);
        }
        break;
    }
    case NrfModeAll: {
        uint8_t ch = 0;
        while(furi_get_tick() < end && !nrf_stop) {
            nrf24_carrier(ch);
            ch = (ch + 1) % 126;
            furi_delay_ms(2);
        }
        break;
    }
    case NrfModeHidDisrupt: {
        uint8_t ch = 20;
        while(furi_get_tick() < end && !nrf_stop) {
            nrf24_carrier(ch);
            ch++;
            if(ch > 50) ch = 20;
            furi_delay_ms(4);
        }
        break;
    }
    }
    nrf24_stop();
}

void nrf24_scan(int8_t* out, size_t n) {
    if(!nrf_inited) nrf24_init();
    size_t count = n < 126 ? n : 126;
    for(size_t ch = 0; ch < count && !nrf_stop; ch++) {
        nrf_set_channel((uint8_t)ch);
        nrf_set_rx();
        furi_delay_ms(1);
        out[ch] = (nrf_read_reg(NRF_REG_RPD) & 0x01) ? -64 : -92;
    }
    nrf24_stop();
}

void nrf24_hid_target(uint32_t seconds) {
    if(!nrf_inited) nrf24_init();
    uint8_t best_ch = 40;
    int best_rssi = -100;
    for(uint8_t ch = 20; ch <= 50 && !nrf_stop; ch++) {
        nrf_set_channel(ch);
        nrf_set_rx();
        furi_delay_ms(2);
        if((nrf_read_reg(NRF_REG_RPD) & 0x01) && best_rssi < -64) {
            best_rssi = -64;
            best_ch = ch;
        }
    }
    nrf24_carrier(best_ch);
    uint32_t end = furi_get_tick() + furi_ms_to_ticks(seconds * 1000);
    while(furi_get_tick() < end && !nrf_stop) furi_delay_ms(20);
    nrf24_stop();
}

void nrf24_dump_regs(char* out, size_t out_size) {
    if(!nrf_inited) nrf24_init();
    uint8_t cfg = nrf_read_reg(NRF_REG_CONFIG);
    uint8_t aw = nrf_read_reg(NRF_REG_SETUP_AW);
    uint8_t rf = nrf_read_reg(NRF_REG_RF_SETUP);
    uint8_t ch = nrf_read_reg(NRF_REG_RF_CH);
    uint8_t en = nrf_read_reg(NRF_REG_EN_AA);
    snprintf(out, out_size,
        "NRF24 REGISTERS\n"
        "CONFIG  : 0x%02X\n"
        "SETUP_AW: 0x%02X\n"
        "RF_SETUP: 0x%02X\n"
        "RF_CH   : 0x%02X (%u)\n"
        "EN_AA   : 0x%02X\n"
        "SPI %s",
        cfg, aw, rf, ch, ch, en,
        aw == 0x03 ? "OK" : "FAIL");
    nrf24_stop();
}
