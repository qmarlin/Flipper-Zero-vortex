#include "vortex.h"

enum {
    ViewMenu = 0,
    ViewRunning,
    ViewText,
};

enum { EventJobDone = 0x100, EventTextClose };

typedef enum {
    JobNone, JobNrfRun, JobNrfHidTarget, JobCcJam, JobCcSweep,
    JobCcListen, JobCcSweep4, JobCcCellScan,
    JobTestNrf, JobTestCc, JobTestEsp,
    JobEspCmd, JobEspSpam, JobWifiScan, JobWifiCrack,
} JobKind;

typedef enum {
    TabNRF24 = 0,
    TabCC1101,
    TabWiFi,
    TabOther,
    TabCount,
} Tab;

typedef struct {
    Gui* gui;
    ViewDispatcher* vd;
    Submenu* menu;
    Widget* running_widget;
    Widget* text_widget;
    FuriTimer* text_timer;
    FuriThread* worker;
    volatile bool worker_running;
    volatile bool stop_requested;
    int current_view;
    Tab current_tab;
    JobKind job_kind;
    NrfMode nrf_mode;
    CcMode cc_mode;
    uint32_t seconds;
    uint32_t f1, f2, step;
    char esp_cmd[128];
    char result[1024];
    char wifi_ssid[64];
    char wifi_bssid[32];
    int wifi_rssi;
} VortexApp;

static void show_text(VortexApp* app, const char* text) {
    if(app->text_widget) {
        view_dispatcher_switch_to_view(app->vd, ViewMenu);
        view_dispatcher_remove_view(app->vd, ViewText);
        widget_free(app->text_widget);
        app->text_widget = NULL;
    }
    app->text_widget = widget_alloc();
    widget_add_string_multiline_element(
        app->text_widget, 0, 0, AlignLeft, AlignTop, FontSecondary, text);
    view_dispatcher_add_view(app->vd, ViewText, widget_get_view(app->text_widget));
    view_dispatcher_switch_to_view(app->vd, ViewText);
    app->current_view = ViewText;
    furi_timer_start(app->text_timer, furi_ms_to_ticks(3500));
}

static bool check_module_present(VortexApp* app) {
    switch(app->job_kind) {
    case JobNrfRun:
    case JobNrfHidTarget:
    case JobTestNrf:
        if(!nrf24_present()) {
            strncpy(app->result,
                "NRF24 not detected.\nCheck SPI pins:\nCSN=A4, CE=B2.",
                sizeof(app->result) - 1);
            return false;
        }
        return true;

    case JobCcJam:
    case JobCcSweep:
    case JobCcListen:
    case JobCcSweep4:
    case JobCcCellScan:
    case JobTestCc:
        if(!cc1101_init()) {
            strncpy(app->result,
                "CC1101 not detected.\nCheck external module\nand SPI connection.",
                sizeof(app->result) - 1);
            return false;
        }
        return true;

    case JobEspCmd:
    case JobEspSpam:
    case JobWifiScan:
    case JobWifiCrack:
    case JobTestEsp:
        if(!esp32_ping()) {
            strncpy(app->result,
                "ESP32 not responding.\nCheck UART (13/14)\nand Marauder firmware.",
                sizeof(app->result) - 1);
            return false;
        }
        return true;

    default:
        return true;
    }
}

static int32_t worker_thread(void* ctx) {
    VortexApp* app = ctx;
    nrf24_clear_stop();
    cc1101_clear_stop();

    if(!check_module_present(app)) {
        app->worker_running = false;
        view_dispatcher_send_custom_event(app->vd, EventJobDone);
        return 0;
    }

    switch(app->job_kind) {
    case JobNrfRun:
        nrf24_run(app->nrf_mode, app->seconds);
        snprintf(app->result, sizeof(app->result), "NRF24 run done.");
        break;
    case JobNrfHidTarget:
        nrf24_hid_target(app->seconds);
        snprintf(app->result, sizeof(app->result), "NRF24 HID target done.");
        break;
    case JobCcJam:
        cc1101_jam(app->cc_mode, app->seconds);
        snprintf(app->result, sizeof(app->result), "CC1101 jam done.");
        break;
    case JobCcSweep:
        cc1101_jam_sweep(app->f1, app->f2, app->step, app->seconds);
        snprintf(app->result, sizeof(app->result), "CC1101 sweep done.");
        break;
    case JobCcListen:
        cc1101_listen(app->seconds);
        snprintf(app->result, sizeof(app->result),
            "CC1101 listen %lus\npulses: %lu\nmax: %lu us",
            (unsigned long)app->seconds,
            (unsigned long)cc1101_last_pulses(),
            (unsigned long)cc1101_last_max_us());
        break;
    case JobCcSweep4:
        cc1101_sweep();
        snprintf(app->result, sizeof(app->result), "CC1101 4-band sweep done.");
        break;
    case JobCcCellScan:
        cc1101_cell_scan(app->result, sizeof(app->result));
        break;
    case JobTestNrf:
        tests_nrf(app->result, sizeof(app->result));
        break;
    case JobTestCc:
        tests_cc(app->result, sizeof(app->result));
        break;
    case JobTestEsp:
        tests_esp(app->result, sizeof(app->result));
        break;
    case JobEspCmd: {
        esp32_rx_clear();
        esp32_send(app->esp_cmd);
        furi_delay_ms(1500);
        char rx[300];
        size_t n = esp32_rx_read(rx, sizeof(rx));
        if(n == 0) {
            snprintf(app->result, sizeof(app->result),
                "> %.120s\n(no response)", app->esp_cmd);
        } else {
            snprintf(app->result, sizeof(app->result),
                "> %.120s\n%.280s", app->esp_cmd, rx);
        }
        break;
    }
    case JobEspSpam: {
        esp32_rx_clear();
        esp32_send(app->esp_cmd);
        furi_delay_ms(500);
        char rx[200];
        size_t n = esp32_rx_read(rx, sizeof(rx));
        if(n > 0) {
            snprintf(app->result, sizeof(app->result),
                "> %.120s\n%.200s\n(active, Back stops)", app->esp_cmd, rx);
        } else {
            snprintf(app->result, sizeof(app->result),
                "> %.120s\nBLE spam running.\nBack stops it.", app->esp_cmd);
        }
        uint32_t end = furi_get_tick() + furi_ms_to_ticks(120000);
        while(furi_get_tick() < end && !app->stop_requested) furi_delay_ms(200);
        esp32_send("stop");
        break;
    }
    case JobWifiScan:
        wifi_scan_aps(app->result, sizeof(app->result));
        break;
    case JobWifiCrack: {
        char cmd[128];
        snprintf(cmd, sizeof(cmd),
            "attack -t deauth -s 00:11:22:33:44:55 -d 66:77:88:99:AA:BB");
        esp32_rx_clear();
        esp32_send(cmd);
        furi_delay_ms(800);
        char rx[256];
        esp32_rx_read(rx, sizeof(rx));
        snprintf(app->result, sizeof(app->result),
            "WiFi probe attempt\nSSID: %.32s\nBSSID: %.17s\nRSSI: %d dBm\n"
            "Distance: ~%.1f m\nResponse: %.120s\n\n"
            "Note: no on-device\npassword guessing.\nUse PMKID capture\n+ hashcat offline.",
            app->wifi_ssid, app->wifi_bssid, app->wifi_rssi,
            (double)rssi_to_distance(app->wifi_rssi, -40, 3.0f),
            rx);
        break;
    }
    default: break;
    }

    app->worker_running = false;
    view_dispatcher_send_custom_event(app->vd, EventJobDone);
    return 0;
}

static void start_worker(VortexApp* app) {
    app->stop_requested = false;
    app->worker_running = true;
    view_dispatcher_switch_to_view(app->vd, ViewRunning);
    app->current_view = ViewRunning;
    app->worker = furi_thread_alloc_ex("vortex_worker", 8192, worker_thread, app);
    furi_thread_start(app->worker);
}

static void start_esp32_cmd(VortexApp* app, const char* cmd, JobKind kind) {
    strncpy(app->esp_cmd, cmd, sizeof(app->esp_cmd) - 1);
    app->esp_cmd[sizeof(app->esp_cmd) - 1] = 0;
    app->job_kind = kind;
    start_worker(app);
}

static bool custom_event_cb(void* ctx, uint32_t event) {
    VortexApp* app = ctx;
    if(event == EventJobDone) {
        if(app->worker) {
            furi_thread_join(app->worker);
            furi_thread_free(app->worker);
            app->worker = NULL;
        }
        if(app->stop_requested) {
            app->stop_requested = false;
            view_dispatcher_switch_to_view(app->vd, ViewMenu);
            app->current_view = ViewMenu;
        } else {
            show_text(app, app->result);
        }
        return true;
    }
    if(event == EventTextClose) {
        if(app->current_view == ViewText) {
            view_dispatcher_switch_to_view(app->vd, ViewMenu);
            view_dispatcher_remove_view(app->vd, ViewText);
            widget_free(app->text_widget);
            app->text_widget = NULL;
            app->current_view = ViewMenu;
        }
        return true;
    }
    return false;
}

static void text_timer_cb(void* ctx) {
    VortexApp* app = ctx;
    view_dispatcher_send_custom_event(app->vd, EventTextClose);
}

static bool nav_event_cb(void* ctx) {
    VortexApp* app = ctx;
    if(app->worker_running) {
        app->stop_requested = true;
        nrf24_request_stop();
        cc1101_request_stop();
        return true;
    }
    if(app->current_view == ViewText) {
        furi_timer_stop(app->text_timer);
        view_dispatcher_switch_to_view(app->vd, ViewMenu);
        view_dispatcher_remove_view(app->vd, ViewText);
        widget_free(app->text_widget);
        app->text_widget = NULL;
        app->current_view = ViewMenu;
        return true;
    }
    return false;
}

static void build_menu_for_tab(VortexApp* app, Tab tab);

static void open_tab(VortexApp* app, Tab tab) {
    app->current_tab = tab;
    build_menu_for_tab(app, tab);
    view_dispatcher_switch_to_view(app->vd, ViewMenu);
    app->current_view = ViewMenu;
}

static void menu_cb(void* context, uint32_t index) {
    VortexApp* app = context;

    if(index < (uint32_t)TabCount) {
        open_tab(app, (Tab)index);
        return;
    }

    switch(app->current_tab) {
    case TabNRF24:
        switch(index) {
        case 4: app->job_kind = JobNrfRun; app->nrf_mode = NrfModeCw; app->seconds = 30; start_worker(app); break;
        case 5: app->job_kind = JobNrfRun; app->nrf_mode = NrfModeBleAdv; app->seconds = 30; start_worker(app); break;
        case 6: app->job_kind = JobNrfRun; app->nrf_mode = NrfModeBleReact; app->seconds = 30; start_worker(app); break;
        case 7: app->job_kind = JobNrfRun; app->nrf_mode = NrfModeBleFull; app->seconds = 30; start_worker(app); break;
        case 8: app->job_kind = JobNrfRun; app->nrf_mode = NrfModeWifi1; app->seconds = 30; start_worker(app); break;
        case 9: app->job_kind = JobNrfRun; app->nrf_mode = NrfModeWifi6; app->seconds = 30; start_worker(app); break;
        case 10: app->job_kind = JobNrfRun; app->nrf_mode = NrfModeWifi11; app->seconds = 30; start_worker(app); break;
        case 11: app->job_kind = JobNrfRun; app->nrf_mode = NrfModeWifiAll; app->seconds = 30; start_worker(app); break;
        case 12: app->job_kind = JobNrfRun; app->nrf_mode = NrfModeAll; app->seconds = 30; start_worker(app); break;
        case 13: app->job_kind = JobNrfRun; app->nrf_mode = NrfModeHidDisrupt; app->seconds = 30; start_worker(app); break;
        case 14: app->job_kind = JobNrfHidTarget; app->seconds = 15; start_worker(app); break;
        case 15: {
            if(!nrf24_present()) {
                show_text(app, "NRF24 not detected.\nCheck SPI pins:\nCSN=A4, CE=B2.");
                break;
            }
            char regs[256];
            nrf24_dump_regs(regs, sizeof(regs));
            show_text(app, regs);
            break;
        }
        case 16: app->job_kind = JobTestNrf; start_worker(app); break;
        default: break;
        }
        break;

    case TabCC1101:
        switch(index) {
        case 4: app->job_kind = JobCcJam; app->cc_mode = CcModeOokCarrier; app->seconds = 30; start_worker(app); break;
        case 5: app->job_kind = JobCcJam; app->cc_mode = CcModeOok2k; app->seconds = 30; start_worker(app); break;
        case 6: app->job_kind = JobCcJam; app->cc_mode = CcModeOok650; app->seconds = 30; start_worker(app); break;
        case 7: app->job_kind = JobCcJam; app->cc_mode = CcMode2Fsk2k; app->seconds = 30; start_worker(app); break;
        case 8: app->job_kind = JobCcJam; app->cc_mode = CcMode2Fsk47k; app->seconds = 30; start_worker(app); break;
        case 9: app->job_kind = JobCcJam; app->cc_mode = CcMode2Fsk650; app->seconds = 30; start_worker(app); break;
        case 10: app->job_kind = JobCcJam; app->cc_mode = CcModeMsk; app->seconds = 30; start_worker(app); break;
        case 11: app->job_kind = JobCcJam; app->cc_mode = CcModeGfsk; app->seconds = 30; start_worker(app); break;
        case 12: app->job_kind = JobCcJam; app->cc_mode = CcModeWhiteNoise; app->seconds = 30; start_worker(app); break;
        case 13: app->job_kind = JobCcJam; app->cc_mode = CcModeChirp; app->seconds = 30; start_worker(app); break;
        case 14: app->job_kind = JobCcJam; app->cc_mode = CcModeRandom; app->seconds = 30; start_worker(app); break;
        case 15:
            app->job_kind = JobCcSweep; app->f1 = 315000000; app->f2 = 348000000;
            app->step = 100000; app->seconds = 30; start_worker(app); break;
        case 16:
            app->job_kind = JobCcSweep; app->f1 = 779000000; app->f2 = 928000000;
            app->step = 200000; app->seconds = 30; start_worker(app); break;
        case 17: app->job_kind = JobCcListen; app->seconds = 10; start_worker(app); break;
        case 18: app->job_kind = JobCcSweep4; start_worker(app); break;
        case 19: app->job_kind = JobCcCellScan; start_worker(app); break;
        case 20: {
            if(!cc1101_init()) {
                show_text(app, "CC1101 not detected.\nCheck external module\nand SPI connection.");
                break;
            }
            char regs[256];
            cc1101_dump_regs(regs, sizeof(regs));
            show_text(app, regs);
            break;
        }
        case 21: app->job_kind = JobTestCc; start_worker(app); break;
        default: break;
        }
        break;

    case TabWiFi:
        switch(index) {
        case 4: app->job_kind = JobWifiScan; start_worker(app); break;
        case 5: start_esp32_cmd(app, "scan ap", JobEspCmd); break;
        case 6: start_esp32_cmd(app, "attack -t deauth", JobEspCmd); break;
        case 7: start_esp32_cmd(app, "sniffpmkid -c 6 -d", JobEspCmd); break;
        case 8: start_esp32_cmd(app, "evilportal -c setap", JobEspCmd); break;
        case 9: start_esp32_cmd(app, "attack -t beacon -r", JobEspCmd); break;
        case 10: start_esp32_cmd(app, "blespam -t apple", JobEspSpam); break;
        case 11: start_esp32_cmd(app, "blespam -t windows", JobEspSpam); break;
        case 12: start_esp32_cmd(app, "blespam -t google", JobEspSpam); break;
        case 13: start_esp32_cmd(app, "blespam -t samsung", JobEspSpam); break;
        case 14: start_esp32_cmd(app, "blespam -t all", JobEspSpam); break;
        case 15: start_esp32_cmd(app, "stop", JobEspCmd); break;
        case 16: start_esp32_cmd(app, "stopscan", JobEspCmd); break;
        case 17: app->job_kind = JobTestEsp; start_worker(app); break;
        default: break;
        }
        break;

    case TabOther:
        switch(index) {
        case 4:
            snprintf(app->result, sizeof(app->result),
                "VORTEX v3.1\nTabs: NRF24/CC1101/WiFi/Other\n"
                "Module checks: active\n"
                "Regs: dump on NRF/CC tabs\n"
                "WiFi: capture + offline crack");
            show_text(app, app->result);
            break;
        case 5: start_esp32_cmd(app, "help", JobEspCmd); break;
        case 6: start_esp32_cmd(app, "karma", JobEspCmd); break;
        case 7: start_esp32_cmd(app, "attack -t probe", JobEspCmd); break;
        case 8: start_esp32_cmd(app, "attack -t beacon -l", JobEspCmd); break;
        default: break;
        }
        break;

    default: break;
    }
}

static void build_menu_for_tab(VortexApp* app, Tab tab) {
    submenu_reset(app->menu);

    submenu_add_item(app->menu, "[ NRF24 ]", 0, menu_cb, app);
    submenu_add_item(app->menu, "[ CC1101 ]", 1, menu_cb, app);
    submenu_add_item(app->menu, "[ WiFi ]", 2, menu_cb, app);
    submenu_add_item(app->menu, "[ Other ]", 3, menu_cb, app);

    switch(tab) {
    case TabNRF24:
        submenu_set_header(app->menu, "NRF24 // 2.4 GHz");
        submenu_add_item(app->menu, "CW 2440 MHz", 4, menu_cb, app);
        submenu_add_item(app->menu, "BLE Adv", 5, menu_cb, app);
        submenu_add_item(app->menu, "BLE React", 6, menu_cb, app);
        submenu_add_item(app->menu, "BLE Full", 7, menu_cb, app);
        submenu_add_item(app->menu, "WiFi ch1", 8, menu_cb, app);
        submenu_add_item(app->menu, "WiFi ch6", 9, menu_cb, app);
        submenu_add_item(app->menu, "WiFi ch11", 10, menu_cb, app);
        submenu_add_item(app->menu, "WiFi all 1-13", 11, menu_cb, app);
        submenu_add_item(app->menu, "ALL 2.4G", 12, menu_cb, app);
        submenu_add_item(app->menu, "HID disrupt", 13, menu_cb, app);
        submenu_add_item(app->menu, "HID target", 14, menu_cb, app);
        submenu_add_item(app->menu, "Dump registers", 15, menu_cb, app);
        submenu_add_item(app->menu, "TEST NRF24", 16, menu_cb, app);
        break;

    case TabCC1101:
        submenu_set_header(app->menu, "CC1101 // Sub-GHz");
        submenu_add_item(app->menu, "OOK carrier", 4, menu_cb, app);
        submenu_add_item(app->menu, "OOK 2K", 5, menu_cb, app);
        submenu_add_item(app->menu, "OOK 650K", 6, menu_cb, app);
        submenu_add_item(app->menu, "2FSK 2K", 7, menu_cb, app);
        submenu_add_item(app->menu, "2FSK 47K", 8, menu_cb, app);
        submenu_add_item(app->menu, "2FSK 650K", 9, menu_cb, app);
        submenu_add_item(app->menu, "MSK", 10, menu_cb, app);
        submenu_add_item(app->menu, "GFSK", 11, menu_cb, app);
        submenu_add_item(app->menu, "White noise", 12, menu_cb, app);
        submenu_add_item(app->menu, "Chirp", 13, menu_cb, app);
        submenu_add_item(app->menu, "Random pulse", 14, menu_cb, app);
        submenu_add_item(app->menu, "Sweep 315-348", 15, menu_cb, app);
        submenu_add_item(app->menu, "Sweep 779-928", 16, menu_cb, app);
        submenu_add_item(app->menu, "Listen 10s", 17, menu_cb, app);
        submenu_add_item(app->menu, "Sweep 4-band", 18, menu_cb, app);
        submenu_add_item(app->menu, "CELL scan", 19, menu_cb, app);
        submenu_add_item(app->menu, "Dump registers", 20, menu_cb, app);
        submenu_add_item(app->menu, "TEST CC1101", 21, menu_cb, app);
        break;

    case TabWiFi:
        submenu_set_header(app->menu, "WiFi // Marauder");
        submenu_add_item(app->menu, "Scan APs (raw)", 4, menu_cb, app);
        submenu_add_item(app->menu, "Scan AP (cmd)", 5, menu_cb, app);
        submenu_add_item(app->menu, "Deauth sweep", 6, menu_cb, app);
        submenu_add_item(app->menu, "PMKID ch6", 7, menu_cb, app);
        submenu_add_item(app->menu, "Evil Portal", 8, menu_cb, app);
        submenu_add_item(app->menu, "Beacon random", 9, menu_cb, app);
        submenu_add_item(app->menu, "BLE spam Apple", 10, menu_cb, app);
        submenu_add_item(app->menu, "BLE spam Windows", 11, menu_cb, app);
        submenu_add_item(app->menu, "BLE spam Google", 12, menu_cb, app);
        submenu_add_item(app->menu, "BLE spam Samsung", 13, menu_cb, app);
        submenu_add_item(app->menu, "BLE spam ALL", 14, menu_cb, app);
        submenu_add_item(app->menu, "BLE spam STOP", 15, menu_cb, app);
        submenu_add_item(app->menu, "stopscan", 16, menu_cb, app);
        submenu_add_item(app->menu, "TEST ESP32", 17, menu_cb, app);
        break;

    case TabOther:
        submenu_set_header(app->menu, "Other // Misc");
        submenu_add_item(app->menu, "About VORTEX", 4, menu_cb, app);
        submenu_add_item(app->menu, "Marauder help", 5, menu_cb, app);
        submenu_add_item(app->menu, "Karma", 6, menu_cb, app);
        submenu_add_item(app->menu, "Probe flood", 7, menu_cb, app);
        submenu_add_item(app->menu, "Beacon list", 8, menu_cb, app);
        break;

    default: break;
    }

    submenu_set_selected_item(app->menu, 0);
}

int32_t vortex_app(void* p) {
    (void)p;
    VortexApp* app = malloc(sizeof(VortexApp));
    memset(app, 0, sizeof(VortexApp));

    app->gui = furi_record_open(RECORD_GUI);
    app->vd = view_dispatcher_alloc();
    view_dispatcher_attach_to_gui(app->vd, app->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_set_event_callback_context(app->vd, app);
    view_dispatcher_set_custom_event_callback(app->vd, custom_event_cb);
    view_dispatcher_set_navigation_event_callback(app->vd, nav_event_cb);

    app->menu = submenu_alloc();
    app->current_tab = TabNRF24;
    build_menu_for_tab(app, TabNRF24);

    app->running_widget = widget_alloc();
    widget_add_string_multiline_element(
        app->running_widget, 0, 0, AlignLeft, AlignTop, FontSecondary,
        "RUNNING...\n\nPress BACK\nto stop.");
    view_dispatcher_add_view(app->vd, ViewRunning, widget_get_view(app->running_widget));
    view_dispatcher_add_view(app->vd, ViewMenu, submenu_get_view(app->menu));

    app->text_timer = furi_timer_alloc(text_timer_cb, FuriTimerTypeOnce, app);
    app->current_view = ViewMenu;
    view_dispatcher_switch_to_view(app->vd, ViewMenu);

    view_dispatcher_run(app->vd);

    if(app->worker) {
        furi_thread_join(app->worker);
        furi_thread_free(app->worker);
    }
    furi_timer_free(app->text_timer);
    nrf24_deinit();
    cc1101_deinit();
    esp32_deinit();
    view_dispatcher_remove_view(app->vd, ViewMenu);
    view_dispatcher_remove_view(app->vd, ViewRunning);
    submenu_free(app->menu);
    widget_free(app->running_widget);
    view_dispatcher_free(app->vd);
    furi_record_close(RECORD_GUI);
    free(app);
    return 0;
}
