#include "cal.h"

typedef struct {
    int8_t day;         // relative to this week's Monday
    int8_t days;        // > 0: all-day event of that length
    int16_t start, end; // minutes
    uint8_t color;
    const char *title;
} sample_t;

static const sample_t samples[] = {
    {-3, 5, 0, 0, COLOR_SAGE, "Parents visiting"},
    {1, 1, 0, 0, COLOR_BANANA, "Recycling day"},
    {3, 2, 0, 0, COLOR_TOMATO, "Release freeze"},
    {9, 3, 0, 0, COLOR_GRAPE, "Conference"},
    {14, 9, 0, 0, COLOR_BASIL, "Holidays"},
    {0, 0, 540, 570, COLOR_PEACOCK, "Standup"},
    {1, 0, 540, 570, COLOR_PEACOCK, "Standup"},
    {2, 0, 540, 570, COLOR_PEACOCK, "Standup"},
    {3, 0, 540, 570, COLOR_PEACOCK, "Standup"},
    {4, 0, 540, 570, COLOR_PEACOCK, "Standup"},
    {0, 0, 660, 750, COLOR_TANGERINE, "Design review"},
    {1, 0, 600, 720, COLOR_BLUEBERRY, "Deep work"},
    {1, 0, 660, 780, COLOR_FLAMINGO, "Lunch with Sam"},
    {1, 0, 690, 750, COLOR_TOMATO, "Dentist"},
    {1, 0, 900, 960, COLOR_LAVENDER, "1:1 with manager"},
    {2, 0, 840, 1020, COLOR_GRAPHITE, "Workshop: e-paper"},
    {3, 0, 780, 840, COLOR_SAGE, "Caf\xC3\xA9 with Zo\xC3\xAB"},
    {4, 0, 960, 1080, COLOR_BASIL, "Climbing"},
    {5, 0, 630, 810, COLOR_BANANA, "Farmers' market"},
    {5, 0, 1140, 1290, COLOR_GRAPE, "Concert"},
    {7, 0, 540, 570, COLOR_PEACOCK, "Standup"},
    {8, 0, 540, 570, COLOR_PEACOCK, "Standup"},
    {8, 0, 720, 780, COLOR_FLAMINGO, "Team lunch"},
    {10, 0, 480, 510, COLOR_TOMATO, "Flight home"},
    {10, 0, 1080, 1200, COLOR_TANGERINE, "Dinner"},
    {10, 0, 840, 900, COLOR_LAVENDER, "Retro"},
    {10, 0, 900, 960, COLOR_LAVENDER, "Planning"},
    {10, 0, 1290, 1500, COLOR_BLUEBERRY, "Late movie"},
    {-6, 0, 600, 660, COLOR_GRAPHITE, "Car service"},
    {17, 0, 1080, 1260, COLOR_TOMATO, "Family dinner"},
};

void cal_load_sample(int32_t today)
{
    int32_t monday = today - (cal_weekday(today) + 6) % 7;
    cal_store_reset(today - 400, today + 400);
    static const cal_calendar_t calendars[] = {
        {1, COLOR_PEACOCK, 1, "Work"}, {2, COLOR_TOMATO, 2, "Personal"}, {3, COLOR_BASIL, 3, "Family"}};
    for (int i = 0; i < 3; i++) cal_store.calendars[i] = calendars[i];
    cal_store.calendar_count = 3;
    cal_store.accounts[0] = (cal_calendar_t){11, COLOR_PEACOCK, 0, "me@work.example"};
    cal_store.accounts[1] = (cal_calendar_t){13, COLOR_TOMATO, 0, "me@home.example"};
    cal_store.account_count = 2;
    for (unsigned i = 0; i < sizeof samples / sizeof *samples; i++) {
        const sample_t *s = &samples[i];
        cal_event_t e = {.all_day = s->days > 0, .color = s->color};
        e.start = s->days ? monday + s->day : cal_epoch(monday + s->day, s->start);
        e.end = s->days ? monday + s->day + s->days : cal_epoch(monday + s->day, s->end);
        cal_copy_text(e.title, sizeof e.title, s->title);
        e.calendar = s->days ? 2 : s->color == COLOR_PEACOCK || s->color == COLOR_LAVENDER ? 0 : 1;
        cal_store_add(&e);
    }
    cal_store_sort();
}
