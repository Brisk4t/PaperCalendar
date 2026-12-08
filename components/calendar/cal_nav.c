#include "cal.h"

const char *const cal_view_names[VIEW_COUNT] = {"Day", "3 days", "Week", "2 weeks", "Month"};

static int32_t week_first(int32_t day, int week_start) { return day - (cal_weekday(day) - week_start + 7) % 7; }

void cal_view_range(cal_view_t v, int32_t anchor, int week_start, int32_t *first, int *days)
{
    int y, m, d;
    switch (v) {
    case VIEW_DAY:
        *first = anchor;
        *days = 1;
        break;
    case VIEW_3DAY:
        *first = anchor;
        *days = 3;
        break;
    case VIEW_WEEK:
        *first = week_first(anchor, week_start);
        *days = 7;
        break;
    case VIEW_2WEEK:
        *first = week_first(anchor, week_start);
        *days = 14;
        break;
    default: {
        // whole weeks covering the month: 4 to 6 rows
        cal_civil_from_day(anchor, &y, &m, &d);
        int32_t start = cal_day_from_civil(y, m, 1);
        int32_t next = m == 12 ? cal_day_from_civil(y + 1, 1, 1) : cal_day_from_civil(y, m + 1, 1);
        *first = week_first(start, week_start);
        *days = (next - *first + 6) / 7 * 7;
    }
    }
}

int32_t cal_view_step(cal_view_t v, int32_t anchor, int dir)
{
    static const int step[] = {[VIEW_DAY] = 1, [VIEW_3DAY] = 3, [VIEW_WEEK] = 7, [VIEW_2WEEK] = 14};
    if (v != VIEW_MONTH) return anchor + dir * step[v];
    // months: go to the 1st, so a 31st never skips a short month
    int y, m, d;
    cal_civil_from_day(anchor, &y, &m, &d);
    m += dir;
    if (m < 1 || m > 12) {
        y += dir;
        m = m < 1 ? 12 : 1;
    }
    return cal_day_from_civil(y, m, 1);
}
