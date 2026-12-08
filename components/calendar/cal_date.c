#include <stdio.h>

#include "cal.h"

const char *const cal_month_names[12] = {"January", "February", "March",     "April",   "May",      "June",
                                         "July",    "August",   "September", "October", "November", "December"};
const char *const cal_weekday_names[7] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};

// Days-from-civil, after Howard Hinnant's date algorithms
int32_t cal_day_from_civil(int y, int m, int d)
{
    y -= m <= 2;
    int era = y / 400, yoe = y - era * 400;
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

void cal_civil_from_day(int32_t day, int *y, int *m, int *d)
{
    int z = day + 719468, era = z / 146097, doe = z - era * 146097;
    int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    *d = doy - (153 * mp + 2) / 5 + 1;
    *m = mp < 10 ? mp + 3 : mp - 9;
    *y = yoe + era * 400 + (*m <= 2);
}

int cal_weekday(int32_t day) { return (day + 4) % 7; }

int32_t cal_local_day(time_t t, int *minute)
{
    struct tm tm;
    localtime_r(&t, &tm);
    if (minute) *minute = tm.tm_hour * 60 + tm.tm_min;
    return cal_day_from_civil(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
}

time_t cal_epoch(int32_t day, int minute)
{
    int y, m, d;
    cal_civil_from_day(day, &y, &m, &d);
    struct tm tm = {.tm_year = y - 1900, .tm_mon = m - 1, .tm_mday = d, .tm_min = minute, .tm_isdst = -1};
    return mktime(&tm);
}

bool cal_parse_date(const char *s, int32_t *day)
{
    int y, m, d;
    if (sscanf(s, "%d-%d-%d", &y, &m, &d) != 3) return false;
    *day = cal_day_from_civil(y, m, d);
    return true;
}

bool cal_parse_rfc3339(const char *s, time_t *out)
{
    int y, mo, d, h, mi, sec, n = 0, oh = 0, om = 0;
    if (sscanf(s, "%d-%d-%dT%d:%d:%d%n", &y, &mo, &d, &h, &mi, &sec, &n) != 6) return false;
    s += n;
    // skip fractions, then read "Z" or the UTC offset
    if (*s == '.') {
        do s++;
        while (*s >= '0' && *s <= '9');
    }
    int sign = *s == '-' ? -1 : 1;
    if ((*s == '+' || *s == '-') && sscanf(s + 1, "%d:%d", &oh, &om) != 2) return false;
    *out = (time_t)cal_day_from_civil(y, mo, d) * 86400 + h * 3600 + mi * 60 + sec - sign * (oh * 3600 + om * 60);
    return true;
}
