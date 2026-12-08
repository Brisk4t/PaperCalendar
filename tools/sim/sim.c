// Dev tool: renders every screen on a PC and checks the portable logic.
// Build and run with tools/sim/run.sh, which writes PNGs to the given folder.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "battery.h"
#include "gcal_parse.h"
#include "gesture.h"
#include "qrcodegen.h"
#include "ui.h"

static void save(const char *dir, const char *name)
{
    static const uint8_t rgb[4][3] = {{25, 25, 28}, {232, 232, 226}, {226, 186, 20}, {176, 32, 28}};
    char path[512];
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6 %d %d 255\n", GFX_W, GFX_H);
    for (int i = 0; i < GFX_W * GFX_H; i++) fwrite(rgb[gfx_get(i % GFX_W, i / GFX_W)], 1, 3, f);
    fclose(f);
}

static void make_qr(ui_qr_t *q, const char *text)
{
    uint8_t tmp[qrcodegen_BUFFER_LEN_MAX], code[qrcodegen_BUFFER_LEN_MAX];
    memset(q, 0, sizeof *q);
    assert(qrcodegen_encodeText(text, tmp, code, qrcodegen_Ecc_LOW, 1, 10, qrcodegen_Mask_AUTO, true));
    q->size = qrcodegen_getSize(code);
    for (int i = 0; i < q->size * q->size; i++) {
        if (qrcodegen_getModule(code, i % q->size, i / q->size)) q->bits[i / 8] |= 1 << (i % 8);
    }
}

static void test_dates(void)
{
    time_t t;
    int y, m, d;
    assert(cal_day_from_civil(1970, 1, 1) == 0 && cal_weekday(0) == 4);
    for (int32_t k = -1000; k < 60000; k++) {
        cal_civil_from_day(k, &y, &m, &d);
        assert(cal_day_from_civil(y, m, d) == k);
    }
    assert(cal_parse_rfc3339("2026-12-08T09:00:00-07:00", &t) && t == 1796745600);
    assert(cal_parse_rfc3339("2026-12-08T16:00:00.123Z", &t) && t == 1796745600);
    int32_t dec31 = cal_day_from_civil(2026, 12, 31);
    assert(cal_view_step(VIEW_MONTH, dec31, 1) == cal_day_from_civil(2027, 1, 1));
    assert(cal_view_step(VIEW_MONTH, dec31, -1) == cal_day_from_civil(2026, 11, 1));
}

// Feeds API-shaped JSON one to seven bytes at a time
static void test_parser(void)
{
    static const char cals[] = "{\"items\":[{\"id\":\"me@x.com\",\"summaryOverride\":\"Mine\",\"summary\":\"me@x.com\",\"backgroundColor\":\"#9fe1e7\",\"selected\":true},"
                               "{\"id\":\"off\",\"backgroundColor\":\"#d50000\"}]}";
    static const char events[] =
        "{ \"nextPageToken\": \"abc\", \"items\": [\n"
        "{\"summary\":\"A \\\"q\\\" \\u00e9 \\ud83d\\ude00\",\"colorId\":\"11\",\"start\":{\"dateTime\":\"2026-12-08T09:00:00-07:00\"},"
        "\"end\":{\"dateTime\":\"2026-12-08T10:00:00-07:00\"}},\n"
        "{\"start\":{\"date\":\"2026-12-24\"},\"end\":{\"date\":\"2026-12-27\"}},\n"
        "{\"summary\":\"no\",\"start\":{\"date\":\"2026-12-24\"},\"end\":{\"date\":\"2026-12-25\"},"
        "\"attendees\":[{\"self\":true,\"responseStatus\":\"declined\"}]}]}";
    for (size_t step = 1; step < 8; step++) {
        static gcal_parser_t p;
        gcal_calendar_t out[GCAL_MAX_CALENDARS];
        memset(&p, 0, sizeof p);
        gcal_parse_calendars_begin(&p, out);
        for (size_t i = 0; i < strlen(cals); i += step) json_stream_feed(&p.js, cals + i, strnlen(cals + i, step));
        assert(p.calendar_count == 1 && !strcmp(out[0].id, "me@x.com") && out[0].color == COLOR_PEACOCK);
        assert(!strcmp(out[0].name, "Mine"));

        cal_store_reset(0, 1);
        gcal_parse_events_begin(&p, 3);
        for (size_t i = 0; i < strlen(events); i += step) json_stream_feed(&p.js, events + i, strnlen(events + i, step));
        cal_event_t *e = cal_store.events;
        assert(cal_store.count == 2 && !strcmp(p.next_page, "abc"));
        assert(!strcmp(e[0].title, "A \"q\" \xC3\xA9 \xF0\x9F\x98\x80") && e[0].color == COLOR_TOMATO);
        assert(e[0].end - e[0].start == 3600 && !e[0].all_day && e[0].calendar == 3);
        // a label wins over colorId
        static const char labelled[] = "{\"items\":[{\"eventLabelId\":\"b-2\",\"colorId\":\"11\",\"start\":{\"date\":\"2026-12-24\"},\"end\":{\"date\":\"2026-12-25\"}}]}";
        static const char list[] = "{\"labelProperties\":{\"eventLabels\":[{\"id\":\"a-1\",\"backgroundColor\":\"#039be5\"},"
                                   "{\"backgroundColor\":\"#ad1457\",\"id\":\"b-2\",\"name\":\"x\"}]}}";
        p.first_event = cal_store.count;
        gcal_parse_events_begin(&p, 0);
        for (size_t i = 0; i < strlen(labelled); i += step) json_stream_feed(&p.js, labelled + i, strnlen(labelled + i, step));
        gcal_parse_labels_begin(&p);
        for (size_t i = 0; i < strlen(list); i += step) json_stream_feed(&p.js, list + i, strnlen(list + i, step));
        assert(p.label_count == 1 && e[2].color == COLOR_RADICCHIO && e[0].color == COLOR_TOMATO);
        assert(e[1].all_day && e[1].end - e[1].start == 3 && e[1].color == COLOR_OF_CALENDAR);
    }
}

// Events use their own color or their calendar's, through the user's mapping
static void test_colors(void)
{
    uint8_t map[COLOR_COUNT];
    memcpy(map, cal_default_styles, sizeof map);
    map[COLOR_PEACOCK] = STYLE_YELLOW_LINES;
    cal_set_styles(map, 0);
    cal_store_reset(0, 1);
    cal_store.calendars[3].color = cal_color_from_hex("#9fe1e7");
    cal_event_t plain = {.calendar = 3, .color = COLOR_OF_CALENDAR}, own = {.calendar = 3, .color = cal_color_from_event_id(11)};
    assert(cal_event_shade(&plain) == &cal_styles[STYLE_YELLOW_LINES] && cal_event_shade(&own) == &cal_styles[STYLE_RED]);
    assert(cal_color_from_hex("#0000ff") == COLOR_COBALT || cal_color_from_hex("#0000ff") == COLOR_BLUEBERRY);
    // all-day events can have one style of their own
    cal_event_t bar = {.calendar = 3, .color = COLOR_TOMATO, .all_day = 1, .start = 1, .end = 2};
    assert(cal_event_shade(&bar) == &cal_styles[STYLE_RED]);
    cal_set_styles(map, STYLE_WHITE_LINES + 1);
    assert(cal_event_shade(&bar) == &cal_styles[STYLE_WHITE_LINES] && cal_event_shade(&own) == &cal_styles[STYLE_RED]);
    cal_set_styles(cal_default_styles, 0);
}

// Plays press / release times for both buttons and returns the gestures seen
static const char *play(const int (*spans)[3], int n)
{
    static char log[64];
    gesture_t g = {0};
    log[0] = 0;
    for (uint32_t t = 1; t < 4000; t += 10) {
        bool down[2] = {false, false};
        for (int i = 0; i < n; i++) {
            if (t >= (uint32_t)spans[i][1] && t < (uint32_t)spans[i][2]) down[spans[i][0]] = true;
        }
        int button;
        gesture_kind_t k = gesture_update(&g, down, t, &button);
        static const char names[] = "-sdhc";
        if (k != GESTURE_NONE) snprintf(log + strlen(log), sizeof log - strlen(log), "%d%c ", button, names[k]);
    }
    return log;
}

static void test_gestures(void)
{
    assert(!strcmp(play((int[][3]){{0, 100, 200}}, 1), "0s "));
    assert(!strcmp(play((int[][3]){{1, 100, 200}, {1, 300, 400}}, 2), "1d "));
    assert(!strcmp(play((int[][3]){{0, 100, 200}, {0, 900, 1000}}, 2), "0s 0s "));
    assert(!strcmp(play((int[][3]){{0, 100, 1500}}, 1), "0h "));
    assert(!strcmp(play((int[][3]){{0, 100, 2500}, {1, 200, 2400}}, 2), "0c "));
    assert(!strcmp(play((int[][3]){{0, 100, 500}, {1, 200, 450}}, 2), "")); // both, let go early
    assert(!strcmp(play((int[][3]){{0, 100, 110}}, 1), ""));                // bounce
    assert(!strcmp(play((int[][3]){{0, 100, 180}, {1, 250, 330}}, 2), "0s 1s "));
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : ".";
    setenv("TZ", "MST7MDT,M3.2.0,M11.1.0", 1);
    tzset();
    test_dates();
    test_parser();
    test_gestures();
    test_colors();
    // the level never drops as the voltage rises
    for (int mv = 3000; mv < 4400; mv++) assert(battery_percent(mv) <= battery_percent(mv + 1));
    assert(battery_percent(3300) == 0 && battery_percent(3840) == 50 && battery_percent(4200) == 100);

    int32_t today = cal_day_from_civil(2026, 12, 8);
    cal_load_sample(today);
    static const char *const files[] = {"day", "3day", "week", "2week", "month"};
    for (int v = 0; v < VIEW_COUNT; v++) {
        ui_state_t s = {.view = v, .anchor = today, .now = cal_epoch(today, 14 * 60 + 20), .battery = 65};
        ui_draw_calendar(&s);
        save(dir, files[v]);
    }
    // every style, over grid lines
    gfx_clear(GFX_WHITE);
    for (int l = 5; l < GFX_H; l += 15) gfx_dotted_h(0, l, GFX_W, GFX_BLACK);
    for (int i = 0; i < STYLE_COUNT; i++) {
        static const char *const names[] = {"Red", "Yellow", "White", "Black", "White lines", "Black lines", "Yellow lines", "Red lines",
                                            "Orange", "Pink", "Dark red", "Pale yellow", "Olive", "Gray", "Light gray", "Dark gray"};
        const gfx_shade_t *st = &cal_styles[i];
        int x = 8 + i % 4 * 98, y = 8 + i / 4 * 73;
        gfx_round_shade(x, y, 88, 62, 3, st);
        gfx_text(x + 5, y + 4, &font_helvR10, names[i], st->text, st->halo);
    }
    save(dir, "styles");

    // cycle: all, 1, 2, 3, all
    for (uint32_t want = 1; want <= 4; want++) {
        cal_filter_set(cal_filter_next_calendar());
        assert(want == 4 ? !cal_filter_shown() : cal_filter_shown()->id == want);
        ui_state_t s = {.view = VIEW_WEEK, .anchor = today, .now = cal_epoch(today, 860)};
        ui_draw_calendar(&s);
        if (want == 2) save(dir, "week-personal");
    }
    // accounts: all, work, home, all; "Family" belongs to both
    static const uint32_t ids[] = {11, 13, 0};
    for (int i = 0; i < 3; i++) {
        int seen[3] = {0};
        cal_filter_set(cal_filter_next_account());
        assert(ids[i] ? cal_filter_shown()->id == ids[i] : !cal_filter_shown());
        for (uint32_t k = 0; k < cal_store.count; k++) seen[cal_store.events[k].calendar] += cal_event_visible(&cal_store.events[k]);
        assert(!!seen[0] == (i != 1) && !!seen[1] == (i != 0) && seen[2]);
        ui_state_t s = {.view = VIEW_2WEEK, .anchor = today + 14, .now = cal_epoch(today, 860), .notice = "Signed out", .battery = 10, .battery_low = true};
        ui_draw_calendar(&s);
        if (i == 1) save(dir, "account");
    }
    ui_qr_t qr;
    make_qr(&qr, "WIFI:T:WPA;S:PaperCalendar-4F24;P:k7m2x9qa;;");
    const char *lines[] = {"1. Scan to join the calendar's Wi-Fi:", "*PaperCalendar-4F24", "*k7m2x9qa",
                           "2. Pick your home network on the page that opens, or go to http://192.168.4.1"};
    ui_draw_message("Wi-Fi setup", lines, 4, &qr);
    save(dir, "setup");
    puts("all checks passed");
}
