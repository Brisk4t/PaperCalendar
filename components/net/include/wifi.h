// Wi-Fi client for syncing, plus the hotspot used for setup.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    char ssid[33];
    int8_t rssi;
    bool open;
} wifi_network_t;

// Blocks until connected with an IP address, or all attempts failed (up to ~35 s)
bool wifi_connect(const char *ssid, const char *pass);
bool wifi_connected(void);
void wifi_ip(char out[16]);
void wifi_start_hotspot(const char *ssid, const char *pass); // can connect as a client at the same time
void wifi_stop_hotspot(void);
int wifi_scan(wifi_network_t *out, int max); // strongest first, no duplicates
void wifi_off(void);

// Answers every DNS query with the hotspot's address, so phones open the setup page by themselves
void captive_dns_start(void);
void captive_dns_stop(void);
