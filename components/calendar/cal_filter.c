#include "cal.h"

// Index of the account or calendar shown; both -1 = everything
static int account = -1, calendar = -1;

static int find(const cal_calendar_t *list, uint32_t count, uint32_t id)
{
    for (uint32_t i = 0; i < count; i++) {
        if (list[i].id == id && id != CAL_ALL) return i;
    }
    return -1;
}

void cal_filter_set(uint32_t id)
{
    account = find(cal_store.accounts, cal_store.account_count, id);
    calendar = find(cal_store.calendars, cal_store.calendar_count, id);
}

// Coming from the other kind of filter, this starts at the first entry
uint32_t cal_filter_next_calendar(void)
{
    uint32_t next = calendar + 1;
    return next < cal_store.calendar_count ? cal_store.calendars[next].id : CAL_ALL;
}

uint32_t cal_filter_next_account(void)
{
    uint32_t next = account + 1;
    return next < cal_store.account_count ? cal_store.accounts[next].id : CAL_ALL;
}

const cal_calendar_t *cal_filter_shown(void)
{
    if (account >= 0) return &cal_store.accounts[account];
    return calendar >= 0 ? &cal_store.calendars[calendar] : NULL;
}

bool cal_event_visible(const cal_event_t *e)
{
    if (account >= 0) return cal_store.calendars[e->calendar].accounts >> account & 1;
    return calendar < 0 || e->calendar == calendar;
}
