// PaperCalendar: wakes up, syncs or handles a button, redraws if needed, goes back to deep sleep.
#include <stdio.h>
#include <time.h>

#include "app.h"
#include "battery.h"
#include "buttons.h"
#include "console.h"
#include "epd.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "power.h"
#include "setup_flow.h"

#define SETTLE_MS 700      // wait for more presses before starting a slow refresh
#define COLD_AWAKE_MS 3000 // gives USB time to connect after power-up

static RTC_DATA_ATTR uint32_t wake_count;

static void on_learned(const int8_t pins[BUTTON_COUNT])
{
    for (int i = 0; i < BUTTON_COUNT; i++) settings.button_pins[i] = pins[i];
    settings_save();
}

// Keeps going until Wi-Fi and Google are set up; sleeps if the user walks away
static void run_setup(void)
{
    if (setup_run()) {
        app_start(true); // time zone or view may have changed
        app_sync(false);
    }
    else if (!power_on_usb()) {
        setup_show_paused();
        power_deep_sleep(0);
    }
}

static void do_action(action_t a)
{
    if (a == ACTION_SETUP) {
        run_setup();
    }
    else {
        app_action(a);
    }
}

static void print_status(void)
{
    time_t now = time(NULL);
    printf("time %s", ctime(&now));
    printf("buttons A=GPIO%d B=GPIO%d, pressed 0x%lx, wakes %lu\n", settings.button_pins[0], settings.button_pins[1],
           (unsigned long)buttons_pressed_pins(), (unsigned long)wake_count);
    int mv = battery_read_mv();
    printf("battery %d mV, %d%%\n", mv, mv < 0 ? -1 : battery_percent(mv));
    printf("wifi %d, google %d, next sync in %lu s, last refresh %lu ms, free heap %lu (lowest %lu)\n", settings_have_wifi(),
           settings_have_google(), (unsigned long)app_seconds_to_next_sync(), (unsigned long)epd_last_refresh_ms(),
           (unsigned long)esp_get_free_heap_size(), (unsigned long)esp_get_minimum_free_heap_size());
}

static void handle_console(void)
{
    int arg = 0;
    switch (console_poll(&arg)) {
    case CONSOLE_STATUS:
        print_status();
        break;
    case CONSOLE_DEMO:
        app_demo();
        break;
    case CONSOLE_SLEEP:
        power_deep_sleep(arg);
    case CONSOLE_ACTION:
        do_action(arg);
        break;
    default:
        break;
    }
}

void app_main(void)
{
    uint32_t woke_by;
    wake_t wake = power_wake_reason(&woke_by);
    settings_load();
    console_start();
    buttons_start(settings.button_pins, woke_by, on_learned);
    epd_init(power_panel_wait);
    power_allow_light_sleep(true);
    app_start(wake == WAKE_COLD);
    if (wake != WAKE_COLD) wake_count++;
    ESP_LOGI("main", "wake reason %d, pins 0x%lx", wake, (unsigned long)woke_by);

    bool ready = settings_have_wifi() && settings_have_google();
    if (!ready) {
        run_setup();
    }
    else if (wake == WAKE_COLD) {
        app_sync(false);
    }
    else if (wake == WAKE_TIMER) {
        app_timer_wake();
    }

    int64_t last_input = esp_timer_get_time();
    while (true) {
        button_event_t ev;
        if (buttons_get(&ev, 50)) {
            do_action(app_action_for(&ev));
            last_input = esp_timer_get_time();
        }
        handle_console();
        if (!buttons_idle()) continue;
        if (app_draw_pending()) {
            if (esp_timer_get_time() - last_input > SETTLE_MS * 1000) app_draw();
            continue;
        }
        if (wake == WAKE_COLD && esp_timer_get_time() < COLD_AWAKE_MS * 1000) continue;
        if (!power_on_usb()) power_deep_sleep(app_seconds_to_next_sync());
        // on USB: same schedule, but awake
        if (settings_have_google() && app_seconds_to_next_sync() <= 1) app_timer_wake();
    }
}
