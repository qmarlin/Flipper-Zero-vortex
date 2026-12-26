#include "vortex.h"

enum { VortexViewMenu, VortexViewRunning, VortexViewText };
enum { EventJobDone = 0x100, EventTextClose };

typedef enum {
    JobNone, JobNrfRun, JobNrfHidTarget, JobCcJam, JobCcSweep,
    JobCcListen, JobCcSweep4, JobCcCellScan,
    JobTestNrf, JobTestCc, JobTestEsp,
    JobEspCmd, JobEspSpam,
} JobKind;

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
    JobKind job_kind;
    NrfMode nrf_mode;
    CcMode cc_mode;
    uint32_t seconds;
    uint32_t f1, f2, step;
    char esp_cmd[128];
    char result[400];
} VortexApp;

static void show_text(VortexApp* app, const char* text) {
    if(app->text_widget) {
        view_dispatcher_switch_to_view(app->vd, VortexViewMenu);
        view_dispatcher_remove_view(app->vd, VortexViewText);
        widget_free(app->text_widget);
        app->text_widget = NULL;
    }
    app->text_widget = widget_alloc();
    widget_add_string_multiline_element(
        app->text_widget, 0, 0, AlignLeft, AlignTop, FontSecondary, text);
    view_dispatcher_add_view(app->vd, VortexViewText, widget_get_view(app->text_widget));
    view_dispatcher_switch_to_view(app->vd, VortexViewText);
    app->current_view = VortexViewText;
    furi_timer_start(app->text_timer, furi_ms_to_ticks(3000));
}

static int32_t worker_thread(void* ctx) {
    VortexApp* app = ctx;
    nrf24_clear_stop();
    cc1101_clear_stop();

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
                "> %s\n(no response from ESP32)", app->esp_cmd);
        } else {
            snprintf(app->result, sizeof(app->result),
                "> %s\n%s", app->esp_cmd, rx);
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
                "> %s\n%s\n(active, Back stops)", app->esp_cmd, rx);
        } else {
            snprintf(app->result, sizeof(app->result),
                "> %s\nBLE spam running.\nBack stops it.", app->esp_cmd);
        }
        uint32_t end = furi_get_tick() + furi_ms_to_ticks(120000);
        while(furi_get_tick() < end && !app->stop_requested) furi_delay_ms(200);
        esp32_send("stop");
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
    view_dispatcher_switch_to_view(app->vd, VortexViewRunning);
    app->current_view = VortexViewRunning;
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
            view_dispatcher_switch_to_view(app->vd, VortexViewMenu);
            app->current_view = VortexViewMenu;
        } else {
            show_text(app, app->result);
        }
        return true;
    }
    if(event == EventTextClose) {
        if(app->current_view == VortexViewText) {
            view_dispatcher_switch_to_view(app->vd, VortexViewMenu);
            view_dispatcher_remove_view(app->vd, VortexViewText);
            widget_free(app->text_widget);
            app->text_widget = NULL;
            app->current_view = VortexViewMenu;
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
    if(app->current_view == VortexViewText) {
        furi_timer_stop(app->text_timer);
        view_dispatcher_switch_to_view(app->vd, VortexViewMenu);
        view_dispatcher_remove_view(app->vd, VortexViewText);
        widget_free(app->text_widget);
        app->text_widget = NULL;
        app->current_view = VortexViewMenu;
        return true;
    }
    /* At menu: return false -> dispatcher default back = exit app */
    return false;
}

static void menu_cb(void* context, uint32_t index) {
    VortexApp* app = context;

    switch(index) {
    /* NRF24 modes */
    case 0:
        app->job_kind = JobNrfRun; app->nrf_mode = NrfModeCw; app->seconds = 30; start_worker(app); break;
    case 1:
        app->job_kind = JobNrfRun; app->nrf_mode = NrfModeBleAdv; app->seconds = 30; start_worker(app); break;
    case 2:
        app->job_kind = JobNrfRun; app->nrf_mode = NrfModeBleReact; app->seconds = 30; start_worker(app); break;
    case 3:
        app->job_kind = JobNrfRun; app->nrf_mode = NrfModeBleFull; app->seconds = 30; start_worker(app); break;
    case 4:
        app->job_kind = JobNrfRun; app->nrf_mode = NrfModeWifi1; app->seconds = 30; start_worker(app); break;
    case 5:
        app->job_kind = JobNrfRun; app->nrf_mode = NrfModeWifi6; app->seconds = 30; start_worker(app); break;
    case 6:
        app->job_kind = JobNrfRun; app->nrf_mode = NrfModeWifi11; app->seconds = 30; start_worker(app); break;
    case 7:
        app->job_kind = JobNrfRun; app->nrf_mode = NrfModeWifiAll; app->seconds = 30; start_worker(app); break;
    case 8:
        app->job_kind = JobNrfRun; app->nrf_mode = NrfModeAll; app->seconds = 30; start_worker(app); break;
    case 9:
        app->job_kind = JobNrfRun; app->nrf_mode = NrfModeHidDisrupt; app->seconds = 30; start_worker(app); break;
    case 10: {
        int8_t rssi[126];
        nrf24_scan(rssi, 126);
        int8_t peak = -100; int peak_ch = 0;
        for(int i = 0; i < 126; i++) if(rssi[i] > peak) { peak = rssi[i]; peak_ch = i; }
        snprintf(app->result, sizeof(app->result),
            "NRF24 scan\npeak ch %d: %d dBm", peak_ch, peak);
        show_text(app, app->result);
        break;
    }

    /* CC1101 jammers */
    case 11:
        app->job_kind = JobCcJam; app->cc_mode = CcModeOokCarrier; app->seconds = 30; start_worker(app); break;
    case 12:
        app->job_kind = JobCcJam; app->cc_mode = CcModeOok2k; app->seconds = 30; start_worker(app); break;
    case 13:
        app->job_kind = JobCcJam; app->cc_mode = CcModeOok650; app->seconds = 30; start_worker(app); break;
    case 14:
        app->job_kind = JobCcJam; app->cc_mode = CcMode2Fsk2k; app->seconds = 30; start_worker(app); break;
    case 15:
        app->job_kind = JobCcJam; app->cc_mode = CcMode2Fsk47k; app->seconds = 30; start_worker(app); break;
    case 16:
        app->job_kind = JobCcJam; app->cc_mode = CcMode2Fsk650; app->seconds = 30; start_worker(app); break;
    case 17:
        app->job_kind = JobCcJam; app->cc_mode = CcModeMsk; app->seconds = 30; start_worker(app); break;
    case 18:
        app->job_kind = JobCcJam; app->cc_mode = CcModeGfsk; app->seconds = 30; start_worker(app); break;
    case 19:
        app->job_kind = JobCcJam; app->cc_mode = CcModeWhiteNoise; app->seconds = 30; start_worker(app); break;
    case 20:
        app->job_kind = JobCcJam; app->cc_mode = CcModeChirp; app->seconds = 30; start_worker(app); break;
    case 21:
        app->job_kind = JobCcJam; app->cc_mode = CcModeRandom; app->seconds = 30; start_worker(app); break;
    case 22:
        app->job_kind = JobCcSweep; app->f1 = 315000000; app->f2 = 348000000;
        app->step = 100000; app->seconds = 30; start_worker(app); break;
    case 23:
        app->job_kind = JobCcSweep; app->f1 = 779000000; app->f2 = 928000000;
        app->step = 200000; app->seconds = 30; start_worker(app); break;
    case 24:
        app->job_kind = JobCcListen; app->seconds = 10; start_worker(app); break;
    case 25:
        app->job_kind = JobCcSweep4; start_worker(app); break;
    case 26:
        app->job_kind = JobCcCellScan; start_worker(app); break;

    /* ESP32 commands */
    case 27:
        start_esp32_cmd(app, "scan ap", JobEspCmd); break;
    case 28:
        start_esp32_cmd(app, "attack -t deauth", JobEspCmd); break;
    case 29:
        start_esp32_cmd(app, "attack -t deauth -b AA:BB:CC:DD:EE:FF", JobEspCmd); break;
    case 30:
        start_esp32_cmd(app, "sniffpmkid -c 6 -d", JobEspCmd); break;
    case 31:
        start_esp32_cmd(app, "evilportal -c setap", JobEspCmd); break;
    case 32:
        start_esp32_cmd(app, "attack -t beacon -r", JobEspCmd); break;
    case 33:
        start_esp32_cmd(app, "blespam -t apple", JobEspSpam); break;
    case 34:
        start_esp32_cmd(app, "blespam -t windows", JobEspSpam); break;
    case 35:
        start_esp32_cmd(app, "blespam -t google", JobEspSpam); break;
    case 36:
        start_esp32_cmd(app, "blespam -t samsung", JobEspSpam); break;
    case 37:
        start_esp32_cmd(app, "blespam -t all", JobEspSpam); break;
    case 38:
        start_esp32_cmd(app, "stop", JobEspCmd); break;

    /* Tests */
    case 39:
        app->job_kind = JobTestNrf; start_worker(app); break;
    case 40:
        app->job_kind = JobTestCc; start_worker(app); break;
    case 41:
        app->job_kind = JobTestEsp; start_worker(app); break;
    case 42:
        snprintf(app->result, sizeof(app->result),
            "VORTEX v2\nNRF24: 10 modes\nCC1101: 14 mods + sweep\n"
            "ESP32: Marauder + response readback\n"
            "CELL: detect only (HW limit)\n"
            "Long ops: Back to stop");
        show_text(app, app->result);
        break;

    /* Extra */
    case 43:
        app->job_kind = JobNrfHidTarget; app->seconds = 15; start_worker(app); break;
    case 44:
        start_esp32_cmd(app, "stopscan", JobEspCmd); break;
    case 45:
        start_esp32_cmd(app, "attack -t beacon -l", JobEspCmd); break;
    case 46:
        start_esp32_cmd(app, "attack -t probe", JobEspCmd); break;
    case 47:
        start_esp32_cmd(app, "karma", JobEspCmd); break;
    case 48:
        start_esp32_cmd(app, "help", JobEspCmd); break;
    }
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
    submenu_set_header(app->menu, "VORTEX v2 // RF BENCH");
    submenu_add_item(app->menu, "NRF24 CW 2440", 0, menu_cb, app);
    submenu_add_item(app->menu, "NRF24 BLE Adv", 1, menu_cb, app);
    submenu_add_item(app->menu, "NRF24 BLE React", 2, menu_cb, app);
    submenu_add_item(app->menu, "NRF24 BLE Full", 3, menu_cb, app);
    submenu_add_item(app->menu, "NRF24 WiFi ch1", 4, menu_cb, app);
    submenu_add_item(app->menu, "NRF24 WiFi ch6", 5, menu_cb, app);
    submenu_add_item(app->menu, "NRF24 WiFi ch11", 6, menu_cb, app);
    submenu_add_item(app->menu, "NRF24 WiFi all", 7, menu_cb, app);
    submenu_add_item(app->menu, "NRF24 ALL 2.4G", 8, menu_cb, app);
    submenu_add_item(app->menu, "NRF24 HID disrupt", 9, menu_cb, app);
    submenu_add_item(app->menu, "NRF24 Scan", 10, menu_cb, app);
    submenu_add_item(app->menu, "CC OOK carrier", 11, menu_cb, app);
    submenu_add_item(app->menu, "CC OOK 2K", 12, menu_cb, app);
    submenu_add_item(app->menu, "CC OOK 650K", 13, menu_cb, app);
    submenu_add_item(app->menu, "CC 2FSK 2K", 14, menu_cb, app);
    submenu_add_item(app->menu, "CC 2FSK 47K", 15, menu_cb, app);
    submenu_add_item(app->menu, "CC 2FSK 650K", 16, menu_cb, app);
    submenu_add_item(app->menu, "CC MSK", 17, menu_cb, app);
    submenu_add_item(app->menu, "CC GFSK", 18, menu_cb, app);
    submenu_add_item(app->menu, "CC white noise", 19, menu_cb, app);
    submenu_add_item(app->menu, "CC chirp", 20, menu_cb, app);
    submenu_add_item(app->menu, "CC random pulse", 21, menu_cb, app);
    submenu_add_item(app->menu, "CC sweep 315-348", 22, menu_cb, app);
    submenu_add_item(app->menu, "CC sweep 779-928", 23, menu_cb, app);
    submenu_add_item(app->menu, "CC Listen 10s", 24, menu_cb, app);
    submenu_add_item(app->menu, "CC Sweep 4-band", 25, menu_cb, app);
    submenu_add_item(app->menu, "CELL scan (detect)", 26, menu_cb, app);
    submenu_add_item(app->menu, "WiFi Scan AP", 27, menu_cb, app);
    submenu_add_item(app->menu, "WiFi Deauth sweep", 28, menu_cb, app);
    submenu_add_item(app->menu, "WiFi Deauth target", 29, menu_cb, app);
    submenu_add_item(app->menu, "WiFi PMKID ch6", 30, menu_cb, app);
    submenu_add_item(app->menu, "WiFi Evil Portal", 31, menu_cb, app);
    submenu_add_item(app->menu, "WiFi Beacon random", 32, menu_cb, app);
    submenu_add_item(app->menu, "BLE spam Apple", 33, menu_cb, app);
    submenu_add_item(app->menu, "BLE spam Windows", 34, menu_cb, app);
    submenu_add_item(app->menu, "BLE spam Google", 35, menu_cb, app);
    submenu_add_item(app->menu, "BLE spam Samsung", 36, menu_cb, app);
    submenu_add_item(app->menu, "BLE spam ALL", 37, menu_cb, app);
    submenu_add_item(app->menu, "BLE spam STOP", 38, menu_cb, app);
    submenu_add_item(app->menu, "TEST NRF24", 39, menu_cb, app);
    submenu_add_item(app->menu, "TEST CC1101", 40, menu_cb, app);
    submenu_add_item(app->menu, "TEST ESP32", 41, menu_cb, app);
    submenu_add_item(app->menu, "About VORTEX", 42, menu_cb, app);
    submenu_add_item(app->menu, "NRF24 HID target", 43, menu_cb, app);
    submenu_add_item(app->menu, "Marauder stopscan", 44, menu_cb, app);
    submenu_add_item(app->menu, "Marauder beacon list", 45, menu_cb, app);
    submenu_add_item(app->menu, "Marauder probe flood", 46, menu_cb, app);
    submenu_add_item(app->menu, "Marauder Karma", 47, menu_cb, app);
    submenu_add_item(app->menu, "Marauder help", 48, menu_cb, app);

    app->running_widget = widget_alloc();
    widget_add_string_multiline_element(
        app->running_widget, 0, 0, AlignLeft, AlignTop, FontSecondary,
        "RUNNING...\n\nPress BACK\nto stop.");
    view_dispatcher_add_view(app->vd, VortexViewRunning, widget_get_view(app->running_widget));
    view_dispatcher_add_view(app->vd, VortexViewMenu, submenu_get_view(app->menu));

    app->text_timer = furi_timer_alloc(text_timer_cb, FuriTimerTypeOnce, app);
    app->current_view = VortexViewMenu;
    view_dispatcher_switch_to_view(app->vd, VortexViewMenu);

    view_dispatcher_run(app->vd);

    if(app->worker) {
        furi_thread_join(app->worker);
        furi_thread_free(app->worker);
    }
    furi_timer_free(app->text_timer);
    nrf24_deinit();
    cc1101_deinit();
    esp32_deinit();
    view_dispatcher_remove_view(app->vd, VortexViewMenu);
    view_dispatcher_remove_view(app->vd, VortexViewRunning);
    submenu_free(app->menu);
    widget_free(app->running_widget);
    view_dispatcher_free(app->vd);
    furi_record_close(RECORD_GUI);
    free(app);
    return 0;
}
