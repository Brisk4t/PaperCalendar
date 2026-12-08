// Battery level through a divider of two equal resistors: battery + to GPIO0 to ground,
// with 100 nF from GPIO0 to ground.
#pragma once

#define BATTERY_PIN 0

int battery_read_mv(void);           // -1 if no divider or battery is connected. Best with Wi-Fi off.
int battery_percent(int millivolts); // single lithium cell, in steps of 5
