// Turns Google Calendar API responses into calendars and events.
#pragma once
#include "cal.h"
#include "json_stream.h"

#define GCAL_MAX_CALENDARS 16 // per account
#define GCAL_ID_LEN 128
#define GCAL_PAGE_TOKEN_LEN 512

typedef struct {
    char id[GCAL_ID_LEN];
    char name[CAL_NAME_LEN];
    uint8_t color;
} gcal_calendar_t;

typedef struct {
    json_stream_t js;
    char buf[GCAL_PAGE_TOKEN_LEN];
    char next_page[GCAL_PAGE_TOKEN_LEN]; // empty on the last page
    // calendar list: only calendars ticked in Google Calendar are kept
    gcal_calendar_t *calendars;
    int calendar_count;
    gcal_calendar_t cal;
    bool selected, primary;
    char email[64]; // the account's address: the id of its main calendar
    // events
    uint8_t calendar;
    bool renamed;
    cal_event_t event;
    uint32_t label;                  // hash of the current event's label id, 0 = none
    uint32_t labels[CAL_MAX_EVENTS]; // the same for every event in cal_store, until resolved
    uint32_t label_count;            // labelled events found since gcal_parse_events_begin()
    uint32_t first_event;            // where this calendar's events start in cal_store
    bool has_start, has_end, skip;
} gcal_parser_t;

void gcal_parse_calendars_begin(gcal_parser_t *p, gcal_calendar_t out[GCAL_MAX_CALENDARS]);
// Adds to cal_store; calendar is the index the events belong to
void gcal_parse_events_begin(gcal_parser_t *p, uint8_t calendar);
// Reads the calendar's label list and colors the labelled events, from first_event on
void gcal_parse_labels_begin(gcal_parser_t *p);
