#include "app.h"

#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "battery.h"
#include "cal.h"
#include "epd.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_rom_crc.h"
#include "event_cache.h"
#include "google.h"
#include "power.h"
#include "ui.h"
#include "wifi.h"

#define BATTERY_LOW 15         // percent; the warning clears again above BATTERY_OK
#define BATTERY_OK 25
#define KEEP_PAGE_S 600        // a timer wake goes back to today unless a button was used this recently
#define CLOCK_VALID 1767225600 // 2026-01-01

static const char *TAG = "app";

// Survives deep sleep, lost on power-off
static RTC_DATA_ATTR struct {
    cal_view_t view;
    int32_t anchor;
    bool follow_today;
    time_t last_input;
    google_result_t sync_result;
    uint32_t screen_crc;
    time_t next_sync;
    uint32_t filter; // account or calendar shown, or CAL_ALL
    int battery;     // percent, -1 = none connected
    bool battery_low;
} state;

static bool pending;

static int32_t today(void) { return cal_local_day(time(NULL), NULL); }

void app_start(bool cold_boot)
{
    setenv("TZ", settings.tz, 1);
    tzset();
    if (cold_boot) {
        memset(&state, 0, sizeof state);
        state.view = settings.view;
        state.follow_today = true;
        state.battery = -1;
    }
    cal_set_styles(settings.color_styles, settings.bar_style);
    event_cache_load();
    cal_filter_set(state.filter);
    if (state.follow_today) state.anchor = today();
}

// ---------------------------------------------------------------- syncing

// Wakes land on round clock times (:00, :30 ...), and skip the quiet hours
static void schedule_next_sync(void)
{
    int minute, every = settings.refresh_min;
    time_t now = time(NULL);
    int32_t day = cal_local_day(now, &minute);
    int next = (minute / every + 1) * every;
    if (next - minute < every / 3) next += every; // woke slightly early
    if (next > 1440) next = 1440;                 // always update at midnight
    int hour = next / 60 % 24, from = settings.quiet_from, to = settings.quiet_to;
    bool quiet = from < to ? hour >= from && hour < to : from > to && (hour >= from || hour < to);
    time_t at = cal_epoch(day, next);
    if (quiet) {
        int32_t next_day = cal_local_day(at, &minute);
        at = cal_epoch(next_day + (minute >= to * 60), to * 60);
    }
    // the sleep clock can run fast by about 1%: aim a little late
    state.next_sync = at + 15 + (at - now) / 100;
}

uint32_t app_seconds_to_next_sync(void)
{
    time_t now = time(NULL);
    return state.next_sync > now ? state.next_sync - now : 1;
}

static bool view_is_cached(void)
{
    int32_t first;
    int days;
    cal_view_range(state.view, state.anchor, settings.week_start, &first, &days);
    return first >= cal_store.from_day && first + days <= cal_store.to_day;
}

// complete: cal_store can be shown, even if one of several accounts was signed out
static google_result_t fetch(bool *complete)
{
    if (!wifi_connect(settings.wifi_ssid, settings.wifi_pass)) return GOOGLE_NO_NETWORK;
    google_result_t r = google_login();
    if (r != GOOGLE_OK) return r;
    // only now is the clock certain after a cold boot
    if (state.follow_today) state.anchor = today();
    int32_t first;
    int days;
    cal_view_range(VIEW_MONTH, state.anchor, settings.week_start, &first, &days);
    r = google_fetch(first - 14, first + 84);
    if (cal_store.truncated && (r == GOOGLE_OK || r == GOOGLE_SIGNED_OUT)) r = google_fetch(first, first + 42); // very busy calendar
    *complete = r == GOOGLE_OK || r == GOOGLE_SIGNED_OUT;
    return r;
}

static void check_battery(void)
{
    int mv = battery_read_mv();
    state.battery = mv < 0 ? -1 : battery_percent(mv);
    state.battery_low = mv >= 0 && state.battery <= (state.battery_low ? BATTERY_OK : BATTERY_LOW);
}

void app_sync(bool user_asked)
{
    check_battery(); // before Wi-Fi pulls the voltage down
    power_allow_light_sleep(false);
    bool complete = false;
    state.sync_result = fetch(&complete);
    wifi_off();
    power_allow_light_sleep(true);
    if (state.sync_result != GOOGLE_OK) ESP_LOGW(TAG, "sync problem: %d", state.sync_result);
    if (complete) {
        event_cache_save();
    }
    else {
        event_cache_load(); // the fetch may have left half a calendar behind
    }
    cal_filter_set(state.filter); // its position may have changed
    schedule_next_sync();
    if (user_asked) app_screen_replaced(); // visible proof that the button worked
    pending = true;
}

void app_timer_wake(void)
{
    if (time(NULL) - state.last_input > KEEP_PAGE_S) state.follow_today = true;
    app_sync(false);
}

// ---------------------------------------------------------------- drawing

void app_draw(void)
{
    static const char *const notices[] = {
        [GOOGLE_NO_NETWORK] = "Offline", [GOOGLE_SIGNED_OUT] = "Signed out", [GOOGLE_ERROR] = "Sync error"};
    pending = false;
    uint32_t crc;
    if (time(NULL) < CLOCK_VALID) {
        // never synced since power-up, so the date isn't known
        const char *const lines[] = {state.sync_result == GOOGLE_SIGNED_OUT ? "Google signed this calendar out."
                                                                           : "Couldn't connect to Wi-Fi or Google.",
                                     "It will try again by itself.", "To change the setup, hold both buttons for two seconds."};
        ui_draw_message("No calendar yet", lines, 3, NULL);
        crc = esp_rom_crc32_le(1, gfx_buffer(), GFX_FB_SIZE);
    }
    else {
        if (state.follow_today) state.anchor = today();
        ui_state_t ui = {.view = state.view,
                         .anchor = state.anchor,
                         .now = time(NULL),
                         .week_start = settings.week_start,
                         .clock_24h = settings.clock_24h,
                         .notice = notices[state.sync_result],
                         .battery = -1};
        // compared without the battery level, so only a new low-battery warning causes a refresh by itself
        ui_draw_calendar(&ui);
        crc = esp_rom_crc32_le(state.battery_low ? 2 : 1, gfx_buffer(), GFX_FB_SIZE);
        ui.battery = state.battery;
        ui.battery_low = state.battery_low;
        ui_draw_calendar(&ui);
    }
    if (crc == state.screen_crc) {
        ESP_LOGI(TAG, "screen unchanged, no refresh");
        return;
    }
    state.screen_crc = epd_show(gfx_buffer(), GFX_FB_SIZE, settings.fast_refresh) == ESP_OK ? crc : 0;
}

void app_screen_replaced(void) { state.screen_crc = 0; }

bool app_draw_pending(void) { return pending; }

// ---------------------------------------------------------------- actions

action_t app_action_for(const button_event_t *ev)
{
    if (ev->kind == GESTURE_CHORD) return ACTION_SETUP; // fixed, so setup can always be reached
    return settings.actions[ev->button][ev->kind - GESTURE_SINGLE];
}

static void go_to(int32_t anchor)
{
    state.anchor = anchor;
    state.follow_today = anchor == today();
}

void app_action(action_t a)
{
    ESP_LOGI(TAG, "action: %s", action_names[a]);
    state.last_input = time(NULL);
    switch (a) {
    case ACTION_NEXT:
    case ACTION_PREV:
        go_to(cal_view_step(state.view, state.anchor, a == ACTION_NEXT ? 1 : -1));
        break;
    case ACTION_TODAY:
        go_to(today());
        break;
    case ACTION_ZOOM_IN:
        if (state.view > VIEW_DAY) state.view--;
        break;
    case ACTION_ZOOM_OUT:
        if (state.view < VIEW_MONTH) state.view++;
        break;
    case ACTION_DAY ... ACTION_MONTH:
        state.view = VIEW_DAY + (a - ACTION_DAY);
        break;
    case ACTION_CYCLE_CALENDARS:
    case ACTION_CYCLE_ACCOUNTS:
        state.filter = a == ACTION_CYCLE_ACCOUNTS ? cal_filter_next_account() : cal_filter_next_calendar();
        cal_filter_set(state.filter);
        break;
    case ACTION_REFRESH:
        app_sync(true);
        return;
    default:
        return;
    }
    pending = true;
    if (!view_is_cached() && settings_have_google()) app_sync(false);
}

void app_demo(void)
{
    struct timeval tv = {.tv_sec = cal_epoch(cal_day_from_civil(2026, 12, 8), 14 * 60 + 20)};
    if (time(NULL) < CLOCK_VALID) settimeofday(&tv, NULL);
    go_to(today());
    cal_load_sample(today());
    app_screen_replaced();
    pending = true;
}
