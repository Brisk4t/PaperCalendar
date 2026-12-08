// Everything that survives a power cut, kept in NVS.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "cal.h"

// What a button gesture can do. Saved by number, so only add at the end.
typedef enum {
    ACTION_NONE, ACTION_NEXT, ACTION_PREV, ACTION_TODAY, ACTION_ZOOM_IN, ACTION_ZOOM_OUT, ACTION_REFRESH, ACTION_SETUP,
    ACTION_DAY, ACTION_3DAY, ACTION_WEEK, ACTION_2WEEK, ACTION_MONTH,
    ACTION_CYCLE_CALENDARS, // all, then each one on its own
    ACTION_CYCLE_ACCOUNTS,
    ACTION_COUNT
} action_t;
extern const char *const action_names[ACTION_COUNT];

#define MAX_ACCOUNTS 4

typedef struct {
    char email[64];
    char refresh_token[512];
    uint8_t signed_out; // Google rejected the token: needs signing in again
} account_t;

// New fields go at the end: older saved settings then still load
typedef struct {
    char wifi_ssid[33], wifi_pass[65];
    char client_id[128], client_secret[64];
    char old_refresh_token[512]; // from before multiple accounts, moved to accounts[0] on load
    char tz[48];            // POSIX time zone, set by the browser
    uint8_t view;           // cal_view_t shown after power-up
    uint8_t week_start;     // 0 = Sunday
    uint8_t clock_24h;
    uint8_t fast_refresh;   // quicker panel waveform, slightly weaker colors
    uint16_t refresh_min;   // minutes between syncs
    uint8_t quiet_from, quiet_to; // hours without syncs; equal = never quiet
    int8_t button_pins[2];  // -1 = not learned yet
    uint8_t actions[2][3];  // [button][single, double, hold]
    account_t accounts[MAX_ACCOUNTS]; // used ones first
    uint8_t color_styles[COLOR_COUNT]; // cal_style_t for each cal_color_t
    uint8_t bar_style;                 // all-day and multi-day events, see cal_set_styles()
} settings_t;

extern settings_t settings;

void settings_load(void);
void settings_save(void);
static inline bool settings_have_wifi(void) { return settings.wifi_ssid[0] != 0; }
int settings_account_count(void);
static inline bool settings_have_google(void) { return settings_account_count() > 0; }
