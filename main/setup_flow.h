#pragma once
#include <stdbool.h>

// Runs the hotspot and the setup page until the user is done or stops using it.
// Returns true once both Wi-Fi and Google are set up.
bool setup_run(void);
void setup_show_paused(void); // shown while asleep with setup unfinished
