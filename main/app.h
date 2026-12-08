// The calendar itself: what's on screen, when to sync, and what the buttons do.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "buttons.h"
#include "settings.h"

void app_start(bool cold_boot);
void app_sync(bool user_asked); // fetches from Google; failures show up as a notice in the header
void app_draw(void);            // skips the refresh if the screen wouldn't change
void app_action(action_t a);
action_t app_action_for(const button_event_t *ev);
bool app_draw_pending(void);
uint32_t app_seconds_to_next_sync(void);
void app_timer_wake(void);
void app_screen_replaced(void); // something else was drawn: redraw even if the calendar is unchanged
void app_demo(void);            // made-up events, until the next sync
