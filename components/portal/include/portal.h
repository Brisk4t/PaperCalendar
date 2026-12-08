// Setup web page: Wi-Fi network, Google sign-in, settings and buttons.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum { PORTAL_WIFI_IDLE, PORTAL_WIFI_CONNECTING, PORTAL_WIFI_OK, PORTAL_WIFI_FAILED } portal_wifi_t;

void portal_start(void);
void portal_stop(void);
// A network picked on the page; stays valid until the next call
bool portal_take_wifi_request(const char **ssid, const char **pass);
void portal_set_wifi_state(portal_wifi_t state);
bool portal_finished(void);      // "Done" was clicked
uint32_t portal_idle_s(void);    // seconds since the page was last used
