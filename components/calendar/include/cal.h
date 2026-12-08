// Calendar data and logic: dates, events, views and colors. No hardware access.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#include "gfx.h"

// ---- dates: a "day" is the number of days since 1970-01-01 in local civil time
int32_t cal_day_from_civil(int y, int m, int d);
void cal_civil_from_day(int32_t day, int *y, int *m, int *d);
int cal_weekday(int32_t day);                       // 0 = Sunday
int32_t cal_local_day(time_t t, int *minute);       // local day, and minute of the day if not NULL
time_t cal_epoch(int32_t day, int minute);          // local day + minute -> UTC
bool cal_parse_rfc3339(const char *s, time_t *out); // "2026-12-08T09:00:00-07:00"
bool cal_parse_date(const char *s, int32_t *day);   // "2026-12-08"
extern const char *const cal_month_names[12];
extern const char *const cal_weekday_names[7]; // "SUN" ...

// ---- events
#define CAL_MAX_EVENTS 400
#define CAL_TITLE_LEN 45
#define CAL_MAX_CALENDARS 24
#define CAL_MAX_ACCOUNTS 4
#define CAL_NAME_LEN 32

typedef struct {
    uint32_t start, end; // UTC seconds; for all-day events local days, end exclusive
    uint8_t all_day;
    uint8_t color;    // cal_color_t, or COLOR_OF_CALENDAR
    uint8_t calendar; // index into cal_store.calendars
    char title[CAL_TITLE_LEN];
} cal_event_t;

typedef struct {
    uint32_t id; // hash of Google's id (for accounts: of the address), stays the same between syncs
    uint8_t color; // cal_color_t
    uint8_t accounts; // bit per account that has this calendar; shared ones have several
    char name[CAL_NAME_LEN];
} cal_calendar_t;

typedef struct {
    int32_t from_day, to_day; // range that was fetched, to_day exclusive
    uint32_t count;
    uint32_t truncated; // more events existed than fit
    uint32_t account_count, calendar_count;
    cal_calendar_t accounts[CAL_MAX_ACCOUNTS];
    cal_calendar_t calendars[CAL_MAX_CALENDARS];
    cal_event_t events[CAL_MAX_EVENTS]; // last, so only the used part is saved to flash
} cal_store_t;

extern cal_store_t cal_store;

void cal_store_reset(int32_t from_day, int32_t to_day);
bool cal_store_add(const cal_event_t *e);
void cal_store_sort(void);
// Local days the event touches; last is inclusive
void cal_event_days(const cal_event_t *e, int32_t *first, int32_t *last);
// True for events drawn as bars: all-day ones and timed ones of 24 h or more
bool cal_event_is_bar(const cal_event_t *e);
void cal_copy_text(char *dst, size_t size, const char *src); // cuts at a UTF-8 boundary
void cal_load_sample(int32_t today);                          // made-up events for testing the UI

// ---- showing everything, one account or one calendar
#define CAL_ALL 0
#define CAL_ACCOUNT_BIT 0x80000000 // an account's id is its main calendar's id with this bit flipped
void cal_filter_set(uint32_t id); // account or calendar id, or CAL_ALL; unknown ids show all
// The id after the current one: all, first, second, ... all
uint32_t cal_filter_next_calendar(void);
uint32_t cal_filter_next_account(void);
const cal_calendar_t *cal_filter_shown(void); // account or calendar, NULL while all are shown
bool cal_event_visible(const cal_event_t *e);

// ---- views, ordered from zoomed in to zoomed out
typedef enum { VIEW_DAY, VIEW_3DAY, VIEW_WEEK, VIEW_2WEEK, VIEW_MONTH, VIEW_COUNT } cal_view_t;
extern const char *const cal_view_names[VIEW_COUNT];

void cal_view_range(cal_view_t v, int32_t anchor, int week_start, int32_t *first, int *days);
int32_t cal_view_step(cal_view_t v, int32_t anchor, int dir); // anchor of the next (1) / previous (-1) page

// ---- colors: every Google color has a display style, which the user can change
typedef enum {
    COLOR_TOMATO, COLOR_FLAMINGO, COLOR_CHERRY, COLOR_RADICCHIO, COLOR_TANGERINE, COLOR_PUMPKIN, COLOR_MANGO,
    COLOR_BANANA, COLOR_CITRON, COLOR_AVOCADO, COLOR_PISTACHIO, COLOR_SAGE, COLOR_BASIL, COLOR_EUCALYPTUS,
    COLOR_PEACOCK, COLOR_COBALT, COLOR_BLUEBERRY, COLOR_LAVENDER, COLOR_WISTERIA, COLOR_AMETHYST, COLOR_GRAPE,
    COLOR_COCOA, COLOR_BIRCH, COLOR_GRAPHITE, COLOR_COUNT,
    COLOR_OF_CALENDAR = 0xFF // event without a color of its own
} cal_color_t;

// Both lists are saved by number and repeated in the setup page: only add at the end
typedef enum {
    STYLE_RED, STYLE_YELLOW, STYLE_WHITE, STYLE_BLACK, STYLE_WHITE_LINES, STYLE_BLACK_LINES, STYLE_YELLOW_LINES,
    STYLE_RED_LINES, STYLE_ORANGE, STYLE_PINK, STYLE_DARK_RED, STYLE_PALE_YELLOW, STYLE_OLIVE, STYLE_GRAY,
    STYLE_LIGHT_GRAY, STYLE_DARK_GRAY, STYLE_COUNT
} cal_style_t;

extern const gfx_shade_t cal_styles[STYLE_COUNT];
extern const uint8_t cal_default_styles[COLOR_COUNT];

// bar_style: 0 = all-day and multi-day events use their color like any other, n + 1 = always cal_style_t n
void cal_set_styles(const uint8_t styles[COLOR_COUNT], uint8_t bar_style);
const gfx_shade_t *cal_color_shade(uint8_t color);
const gfx_shade_t *cal_event_shade(const cal_event_t *e); // its own color, or its calendar's
cal_color_t cal_color_from_event_id(int color_id);        // Google event colorId 1..11
cal_color_t cal_color_from_hex(const char *hex);          // calendar color as the API gives it, "#rrggbb"
