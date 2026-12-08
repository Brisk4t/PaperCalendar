#include "battery.h"

// Resting voltage of a typical lithium polymer cell. 0% is where the 3.3 V regulator runs out of headroom.
static const struct {
    int mv, percent;
} curve[] = {{3400, 0},  {3610, 5},  {3690, 10}, {3730, 20}, {3770, 30}, {3800, 40}, {3840, 50},
             {3870, 60}, {3950, 70}, {4020, 80}, {4100, 90}, {4170, 100}};

int battery_percent(int mv)
{
    const int n = sizeof curve / sizeof curve[0];
    if (mv <= curve[0].mv) return 0;
    for (int i = 1; i < n; i++) {
        if (mv >= curve[i].mv) continue;
        // between two points of the curve
        int span = curve[i].mv - curve[i - 1].mv, gain = curve[i].percent - curve[i - 1].percent;
        int percent = curve[i - 1].percent + gain * (mv - curve[i - 1].mv) / span;
        return (percent + 2) / 5 * 5;
    }
    return 100;
}
