#include <stdlib.h>
#include <string.h>

#include "cal.h"

cal_store_t cal_store;

void cal_store_reset(int32_t from_day, int32_t to_day)
{
    // zeroed in full so equal contents always hash the same
    memset(&cal_store, 0, sizeof cal_store);
    cal_store.from_day = from_day;
    cal_store.to_day = to_day;
}

bool cal_store_add(const cal_event_t *e)
{
    if (cal_store.count >= CAL_MAX_EVENTS) {
        cal_store.truncated = 1;
        return false;
    }
    cal_store.events[cal_store.count++] = *e;
    return true;
}

bool cal_event_is_bar(const cal_event_t *e) { return e->all_day || e->end - e->start >= 86400; }

void cal_event_days(const cal_event_t *e, int32_t *first, int32_t *last)
{
    if (e->all_day) {
        *first = e->start;
        *last = e->end > e->start ? e->end - 1 : e->start;
        return;
    }
    *first = cal_local_day(e->start, NULL);
    // an event ending at midnight doesn't touch the next day
    *last = e->end > e->start ? cal_local_day(e->end - 1, NULL) : *first;
}

// Bars first, then by start, then longest first: the order Google stacks them in
static int compare(const void *pa, const void *pb)
{
    const cal_event_t *a = pa, *b = pb;
    bool bar_a = cal_event_is_bar(a), bar_b = cal_event_is_bar(b);
    if (bar_a != bar_b) return bar_b - bar_a;
    if (bar_a) {
        int32_t fa, la, fb, lb;
        cal_event_days(a, &fa, &la);
        cal_event_days(b, &fb, &lb);
        if (fa != fb) return fa < fb ? -1 : 1;
        if (la != lb) return la > lb ? -1 : 1;
    }
    else {
        if (a->start != b->start) return a->start < b->start ? -1 : 1;
        if (a->end != b->end) return a->end > b->end ? -1 : 1;
    }
    return strcmp(a->title, b->title);
}

void cal_store_sort(void) { qsort(cal_store.events, cal_store.count, sizeof(cal_event_t), compare); }

void cal_copy_text(char *dst, size_t size, const char *src)
{
    size_t n = strlen(src);
    if (n >= size) {
        n = size - 1;
        while (n > 0 && ((uint8_t)src[n] & 0xC0) == 0x80) n--;
    }
    memset(dst, 0, size);
    memcpy(dst, src, n);
}
