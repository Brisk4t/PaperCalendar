#include "wifi.h"

#include <string.h>

#include "esp_attr.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

#define BIT_IP BIT0
#define BIT_LOST BIT1
#define ATTEMPT_MS 9000
#define LOW_POWER_DBM4 34 // 8.5 dBm, in quarter dBm

static const char *TAG = "wifi";
static EventGroupHandle_t events;
static esp_netif_t *sta_netif;
static bool hotspot;

// Remembered across deep sleep to skip the channel scan
static RTC_DATA_ATTR struct {
    bool known, low_power;
    uint8_t bssid[6], channel;
    char ssid[33];
} last_ap;

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(events, BIT_IP);
    }
    else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        ESP_LOGW(TAG, "disconnected, reason %d", ((wifi_event_sta_disconnected_t *)data)->reason);
        xEventGroupClearBits(events, BIT_IP);
        xEventGroupSetBits(events, BIT_LOST);
    }
}

static void init_once(void)
{
    if (events) return;
    events = xEventGroupCreate();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    sta_netif = esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));
}

static bool attempt(const char *ssid, const char *pass, bool use_last, bool low_power)
{
    wifi_config_t cfg = {0};
    memcpy(cfg.sta.ssid, ssid, strnlen(ssid, 32));
    memcpy(cfg.sta.password, pass, strnlen(pass, 64));
    cfg.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    if (use_last) {
        cfg.sta.bssid_set = true;
        memcpy(cfg.sta.bssid, last_ap.bssid, 6);
        cfg.sta.channel = last_ap.channel;
    }
    else {
        cfg.sta.scan_method = WIFI_ALL_CHANNEL_SCAN; // strongest access point wins
    }
    esp_wifi_disconnect();
    if (esp_wifi_set_config(WIFI_IF_STA, &cfg) != ESP_OK) return false;
    esp_wifi_set_max_tx_power(low_power ? LOW_POWER_DBM4 : 80);
    vTaskDelay(pdMS_TO_TICKS(use_last ? 1 : 100)); // let a pending disconnect event pass
    xEventGroupClearBits(events, BIT_IP | BIT_LOST);
    if (esp_wifi_connect() != ESP_OK) return false;
    return xEventGroupWaitBits(events, BIT_IP | BIT_LOST, pdFALSE, pdFALSE, pdMS_TO_TICKS(ATTEMPT_MS)) & BIT_IP;
}

bool wifi_connect(const char *ssid, const char *pass)
{
    init_once();
    if (!hotspot) {
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
        ESP_ERROR_CHECK(esp_wifi_start());
    }
    bool known = last_ap.known && strcmp(last_ap.ssid, ssid) == 0;
    bool low = known && last_ap.low_power, ok = known && attempt(ssid, pass, true, low);
    // Some C3 SuperMini boards have a poor antenna match and only connect at reduced power
    for (int i = 0; i < 3 && !ok; i++) {
        low = i > 0;
        ok = attempt(ssid, pass, false, low);
    }
    last_ap.known = false;
    wifi_ap_record_t ap;
    if (ok && esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
        last_ap.known = true;
        last_ap.low_power = low;
        last_ap.channel = ap.primary;
        memcpy(last_ap.bssid, ap.bssid, 6);
        strlcpy(last_ap.ssid, ssid, sizeof last_ap.ssid);
        ESP_LOGI(TAG, "connected, channel %d, %d dBm%s", ap.primary, ap.rssi, low ? ", reduced power" : "");
    }
    return ok;
}

bool wifi_connected(void) { return events && (xEventGroupGetBits(events) & BIT_IP); }

void wifi_ip(char out[16])
{
    esp_netif_ip_info_t ip = {0};
    if (sta_netif) esp_netif_get_ip_info(sta_netif, &ip);
    esp_ip4addr_ntoa(&ip.ip, out, 16);
}

void wifi_start_hotspot(const char *ssid, const char *pass)
{
    init_once();
    wifi_config_t cfg = {.ap = {.max_connection = 4, .authmode = WIFI_AUTH_WPA2_PSK, .channel = 1}};
    strlcpy((char *)cfg.ap.ssid, ssid, sizeof cfg.ap.ssid);
    strlcpy((char *)cfg.ap.password, pass, sizeof cfg.ap.password);
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    esp_wifi_set_max_tx_power(LOW_POWER_DBM4);
    hotspot = true;
    captive_dns_start();
}

void wifi_stop_hotspot(void)
{
    if (!hotspot) return;
    captive_dns_stop();
    esp_wifi_set_mode(WIFI_MODE_STA);
    hotspot = false;
}

int wifi_scan(wifi_network_t *out, int max)
{
    uint16_t found = 0;
    int n = 0;
    if (esp_wifi_scan_start(NULL, true) != ESP_OK) return 0;
    esp_wifi_scan_get_ap_num(&found);
    // records come strongest first
    wifi_ap_record_t ap;
    while (found-- && esp_wifi_scan_get_ap_record(&ap) == ESP_OK) {
        bool skip = ap.ssid[0] == 0 || n >= max;
        for (int i = 0; i < n && !skip; i++) skip = strcmp(out[i].ssid, (char *)ap.ssid) == 0;
        if (skip) continue;
        strlcpy(out[n].ssid, (char *)ap.ssid, sizeof out[n].ssid);
        out[n].rssi = ap.rssi;
        out[n++].open = ap.authmode == WIFI_AUTH_OPEN;
    }
    esp_wifi_clear_ap_list();
    return n;
}

void wifi_off(void)
{
    if (!events) return;
    wifi_stop_hotspot();
    esp_wifi_disconnect();
    esp_wifi_stop();
    xEventGroupClearBits(events, BIT_IP);
}
