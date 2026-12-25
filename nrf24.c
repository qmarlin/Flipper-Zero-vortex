#include "vortex.h"

#define NRF_REG_CONFIG      0x00
#define NRF_REG_EN_AA       0x01
#define NRF_REG_EN_RXADDR   0x02
#define NRF_REG_SETUP_AW    0x03
#define NRF_REG_SETUP_RETR  0x04
#define NRF_REG_RF_CH       0x05
#define NRF_REG_RF_SETUP    0x06
#define NRF_REG_STATUS      0x07
#define NRF_REG_RPD         0x09
#define NRF_REG_RX_ADDR_P0  0x0A
#define NRF_REG_DYNPD       0x1C
#define NRF_REG_FEATURE     0x1D

#define NRF_CMD_R_REGISTER  0x00
#define NRF_CMD_W_REGISTER  0x20
#define NRF_CMD_FLUSH_TX    0xE1
#define NRF_CMD_FLUSH_RX    0xE2

static bool nrf_inited = false;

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

static void nrf_set_channel(uint8_t channel) {
    nrf_write_reg(NRF_REG_RF_CH, channel & 0x7F);
}

static void nrf_set_tx(void) {
    nrf_write_reg(NRF_REG_CONFIG, 0x0E); /* PWR_UP, PRIM_TX, CRC */
    furi_hal_gpio_write(NRF24_CE_PIN, true);
    furi_delay_us(20);
}

static void nrf_set_rx(void) {
    nrf_write_reg(NRF_REG_CONFIG, 0x0F); /* PWR_UP, PRIM_RX, CRC */
    furi_hal_gpio_write(NRF24_CE_PIN, true);
    furi_delay_us(130);
}

void nrf24_init(void) {
    if(nrf_inited) return;

    furi_hal_power_enable_otg(); /* 5V for PA+LNA */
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

void nrf24_carrier(uint8_t channel) {
    if(!nrf_inited) nrf24_init();

    nrf_set_channel(channel);
    /* CONT_WAVE + PLL_LOCK, 0 dBm, 1 Mbps */
    nrf_write_reg(NRF_REG_RF_SETUP, 0x96);
    nrf_set_tx();
}

void nrf24_stop(void) {
    furi_hal_gpio_write(NRF24_CE_PIN, false);
    nrf_write_reg(NRF_REG_RF_SETUP, 0x06);
    nrf_write_reg(NRF_REG_CONFIG, 0x0C);
}

void nrf24_ble_react_run(uint32_t seconds) {
    if(!nrf_inited) nrf24_init();

    const uint8_t channels[3] = {2, 26, 80}; /* 2402, 2426, 2480 MHz */
    uint32_t end = furi_get_tick() + furi_ms_to_ticks(seconds * 1000);

    nrf_set_rx();
    while(furi_get_tick() < end) {
        for(size_t i = 0; i < 3; i++) {
            nrf_set_channel(channels[i]);
            nrf_set_rx();

            /* RPD: 1 when signal above approx -64 dBm */
            if(nrf_read_reg(NRF_REG_RPD) & 0x01) {
                nrf_write_reg(NRF_REG_RF_SETUP, 0x96);
                nrf_set_tx();
                furi_delay_ms(35);
                nrf_stop();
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
        nrf24_carrier(40); /* 2440 MHz */
        break;
    case NrfModeBleAdv: {
        const uint8_t ch[3] = {2, 26, 80};
        size_t i = 0;
        while(furi_get_tick() < end) {
            nrf24_carrier(ch[i++ % 3]);
            furi_delay_ms(3);
        }
        break;
    }
    case NrfModeBleReact:
        nrf24_ble_react_run(seconds);
        return;
    case NrfModeWifi1:
        nrf24_carrier(12); /* 2412 MHz */
        break;
    case NrfModeWifi6:
        nrf24_carrier(37); /* 2437 MHz */
        break;
    case NrfModeWifi11:
        nrf24_carrier(62); /* 2462 MHz */
        break;
    case NrfModeAll: {
        uint8_t ch = 0;
        while(furi_get_tick() < end) {
            nrf24_carrier(ch);
            ch = (ch + 1) % 126;
            furi_delay_ms(2);
        }
        break;
    }
    }

    if(mode != NrfModeBleReact) {
        while(furi_get_tick() < end) {
            furi_delay_ms(10);
        }
    }
    nrf24_stop();
}

void nrf24_scan(int8_t* out, size_t n) {
    if(!nrf_inited) nrf24_init();

    size_t count = n < 126 ? n : 126;
    for(size_t ch = 0; ch < count; ch++) {
        nrf_set_channel((uint8_t)ch);
        nrf_set_rx();
        furi_delay_ms(1);
        out[ch] = (nrf_read_reg(NRF_REG_RPD) & 0x01) ? -64 : -92;
    }
    nrf24_stop();
}

/* nrf24.c addition */
void nrf24_jam_ble_full(uint32_t seconds) {
    if(!nrf_inited) nrf24_init();

    /* Continuous carrier across the three BLE advertising channels,
     * longer dwell than BLE Adv — swamps the advertising interval.
     */
    const uint8_t ch[3] = {2, 26, 80};
    uint32_t end = furi_get_tick() + furi_ms_to_ticks(seconds * 1000);
    size_t i = 0;

    while(furi_get_tick() < end) {
        nrf24_carrier(ch[i++ % 3]);
        furi_delay_ms(8);
    }
    nrf24_stop();
}

void nrf24_jam_wifi_all(uint32_t seconds) {
    if(!nrf_inited) nrf24_init();

    /* 1-13 WiFi channels, 5 ms dwell each */
    uint32_t end = furi_get_tick() + furi_ms_to_ticks(seconds * 1000);
    uint8_t ch = 0;

    while(furi_get_tick() < end) {
        nrf24_carrier(ch);
        ch = (ch + 1) % 13;
        furi_delay_ms(5);
    }
    nrf24_stop();
}
