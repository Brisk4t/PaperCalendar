#include "gcal_parse.h"

#include <stdlib.h>
#include <string.h>

static void copy(char *dst, size_t size, const char *src)
{
    strncpy(dst, src, size - 1);
    dst[size - 1] = 0;
}

static void on_calendar(void *ctx, json_stream_t *js, json_event_t ev, const char *v)
{
    gcal_parser_t *p = ctx;
    if (ev == JSON_OBJECT_BEGIN && json_path_is(js, "items")) {
        memset(&p->cal, 0, sizeof p->cal);
        p->selected = p->renamed = p->primary = false;
    }
    else if (ev == JSON_OBJECT_END && json_path_is(js, "items")) {
        if (p->primary) copy(p->email, sizeof p->email, p->cal.id);
        if (p->selected && p->cal.id[0] && p->calendar_count < GCAL_MAX_CALENDARS) {
            p->calendars[p->calendar_count++] = p->cal;
        }
    }
    else if (ev == JSON_VALUE) {
        if (json_path_is(js, "items.id")) copy(p->cal.id, sizeof p->cal.id, v);
        // a name the user gave the calendar wins over its original one
        if (json_path_is(js, "items.summary") && !p->renamed) cal_copy_text(p->cal.name, sizeof p->cal.name, v);
        if (json_path_is(js, "items.summaryOverride")) {
            cal_copy_text(p->cal.name, sizeof p->cal.name, v);
            p->renamed = true;
        }
        if (json_path_is(js, "items.selected")) p->selected = strcmp(v, "true") == 0;
        if (json_path_is(js, "items.primary")) p->primary = strcmp(v, "true") == 0;
        if (json_path_is(js, "items.backgroundColor")) p->cal.color = cal_color_from_hex(v);
        if (json_path_is(js, "nextPageToken")) copy(p->next_page, sizeof p->next_page, v);
    }
}

// FNV-1a, to compare label ids without storing them
static uint32_t label_hash(const char *s)
{
    uint32_t h = 2166136261u;
    while (*s) h = (h ^ (uint8_t)*s++) * 16777619u;
    return h ? h : 1;
}

static void on_label(void *ctx, json_stream_t *js, json_event_t ev, const char *v)
{
    gcal_parser_t *p = ctx;
    if (ev == JSON_OBJECT_BEGIN) {
        p->label = 0;
        p->cal.color = COLOR_OF_CALENDAR;
    }
    else if (ev == JSON_VALUE) {
        if (json_path_is(js, "labelProperties.eventLabels.id")) p->label = label_hash(v);
        if (json_path_is(js, "labelProperties.eventLabels.backgroundColor")) p->cal.color = cal_color_from_hex(v);
    }
    else if (json_path_is(js, "labelProperties.eventLabels") && p->label) {
        for (uint32_t i = p->first_event; i < cal_store.count; i++) {
            if (p->labels[i] == p->label) cal_store.events[i].color = p->cal.color;
        }
    }
}

// Start and end look alike: either a date (all-day) or a dateTime
static void set_time(gcal_parser_t *p, uint32_t *out, bool *has, const char *v, bool date_only)
{
    int32_t day;
    time_t t;
    if (date_only && cal_parse_date(v, &day)) {
        *out = day;
        *has = true;
        p->event.all_day = 1;
    }
    else if (!date_only && cal_parse_rfc3339(v, &t)) {
        *out = t;
        *has = true;
    }
}

static void on_event(void *ctx, json_stream_t *js, json_event_t ev, const char *v)
{
    gcal_parser_t *p = ctx;
    if (ev == JSON_OBJECT_BEGIN && json_path_is(js, "items")) {
        memset(&p->event, 0, sizeof p->event);
        p->event.color = COLOR_OF_CALENDAR;
        p->event.calendar = p->calendar;
        p->has_start = p->has_end = p->skip = false;
        p->label = 0;
    }
    else if (ev == JSON_OBJECT_END && json_path_is(js, "items")) {
        if (!p->has_start || !p->has_end || p->skip) return;
        if (!p->event.title[0]) cal_copy_text(p->event.title, CAL_TITLE_LEN, "(No title)");
        if (!cal_store_add(&p->event)) return;
        p->labels[cal_store.count - 1] = p->label;
        if (p->label) p->label_count++;
    }
    else if (ev == JSON_VALUE) {
        if (json_path_is(js, "items.summary")) cal_copy_text(p->event.title, CAL_TITLE_LEN, v);
        if (json_path_is(js, "items.colorId")) p->event.color = cal_color_from_event_id(atoi(v));
        if (json_path_is(js, "items.eventLabelId") && v[0]) p->label = label_hash(v);
        if (json_path_is(js, "items.start.date")) set_time(p, &p->event.start, &p->has_start, v, true);
        if (json_path_is(js, "items.start.dateTime")) set_time(p, &p->event.start, &p->has_start, v, false);
        if (json_path_is(js, "items.end.date")) set_time(p, &p->event.end, &p->has_end, v, true);
        if (json_path_is(js, "items.end.dateTime")) set_time(p, &p->event.end, &p->has_end, v, false);
        // the request asks for the user's own attendee entry only
        if (json_path_is(js, "items.attendees.responseStatus") && strcmp(v, "declined") == 0) p->skip = true;
        if (json_path_is(js, "items.eventType") && strcmp(v, "workingLocation") == 0) p->skip = true;
        if (json_path_is(js, "nextPageToken")) copy(p->next_page, sizeof p->next_page, v);
    }
}

void gcal_parse_calendars_begin(gcal_parser_t *p, gcal_calendar_t out[GCAL_MAX_CALENDARS])
{
    p->calendars = out;
    p->next_page[0] = 0;
    json_stream_init(&p->js, p->buf, sizeof p->buf, on_calendar, p);
}

void gcal_parse_events_begin(gcal_parser_t *p, uint8_t calendar)
{
    p->calendar = calendar;
    p->next_page[0] = 0;
    json_stream_init(&p->js, p->buf, sizeof p->buf, on_event, p);
}

void gcal_parse_labels_begin(gcal_parser_t *p)
{
    p->next_page[0] = 0;
    json_stream_init(&p->js, p->buf, sizeof p->buf, on_label, p);
}
