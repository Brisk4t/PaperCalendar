#include "setup_flow.h"

#include <stdio.h>
#include <string.h>

#include "app.h"
#include "console.h"
#include "epd.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "event_cache.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "google.h"
#include "portal.h"
#include "power.h"
#include "qrcode.h"
#include "ui.h"
#include "wifi.h"

#define IDLE_LIMIT_S 900

static ui_qr_t qr;

// Copies the generated code into the UI's bitmap
static void store_qr(esp_qrcode_handle_t code)
{
    int size = esp_qrcode_get_size(code);
    memset(&qr, 0, sizeof qr);
    if (size > UI_QR_MAX) return;
    qr.size = size;
    for (int i = 0; i < size * size; i++) {
        if (esp_qrcode_get_module(code, i % size, i / size)) qr.bits[i / 8] |= 1 << (i % 8);
    }
}

static void show(const char *title, const char *const *lines, int count, const char *qr_text)
{
    qr.size = 0;
    if (qr_text) {
        esp_qrcode_config_t cfg = {.display_func = store_qr, .max_qrcode_version = 10, .qrcode_ecc_level = ESP_QRCODE_ECC_LOW};
        esp_qrcode_generate(&cfg, qr_text);
    }
    ui_draw_message(title, lines, count, &qr);
    epd_show(gfx_buffer(), GFX_FB_SIZE, settings.fast_refresh);
    app_screen_replaced();
}

// No look-alike characters, since people may have to type it
static void random_text(char *out, int n)
{
    static const char chars[] = "abcdefghjkmnpqrstuvwxyz23456789";
    for (int i = 0; i < n; i++) out[i] = chars[esp_random() % (sizeof chars - 1)];
    out[n] = 0;
}

static void show_hotspot(const char *ssid, const char *pass)
{
    char code[80];
    snprintf(code, sizeof code, "WIFI:T:WPA;S:%s;P:%s;;", ssid, pass);
    char name[40], word[16];
    snprintf(name, sizeof name, "*%s", ssid);
    snprintf(word, sizeof word, "*%s", pass);
    const char *const lines[] = {"1. Scan to join the calendar's Wi-Fi, or use this name and password:", name, word,
                                 "2. Pick your home network on the page that opens, or go to http://192.168.4.1"};
    show("Setup: Wi-Fi", lines, 4, code);
}

static void show_page_address(void)
{
    char ip[16], url[32];
    wifi_ip(ip);
    snprintf(url, sizeof url, "http://%s/", ip);
    const char *const lines[] = {"The calendar is on your Wi-Fi.", "With your phone or computer on the same network, scan this or open:",
                                 url, "Sign in to Google there, then press Done."};
    show("Setup: Google", lines, 4, url);
}

bool setup_run(void)
{
    char pass[9], ssid[24];
    uint8_t mac[6];
    const char *new_ssid, *new_pass;
    ESP_LOGI("setup", "starting");
    power_allow_light_sleep(false);

    bool online = settings_have_wifi() && wifi_connect(settings.wifi_ssid, settings.wifi_pass);
    if (!online) {
        random_text(pass, 8);
        esp_read_mac(mac, ESP_MAC_WIFI_STA);
        snprintf(ssid, sizeof ssid, "PaperCalendar-%02X%02X", mac[4], mac[5]);
        wifi_start_hotspot(ssid, pass);
    }
    portal_start();
    if (online) {
        show_page_address();
    }
    else {
        show_hotspot(ssid, pass);
    }

    while (!portal_finished() && portal_idle_s() < IDLE_LIMIT_S) {
        // presses here are for learning pins; only holding both buttons does something: leave
        button_event_t ev;
        int arg;
        if (buttons_get(&ev, 100) && ev.kind == GESTURE_CHORD) break;
        if (console_poll(&arg) != CONSOLE_NONE) break;
        if (!portal_take_wifi_request(&new_ssid, &new_pass)) continue;
        if (!wifi_connect(new_ssid, new_pass)) {
            portal_set_wifi_state(PORTAL_WIFI_FAILED);
            continue;
        }
        strlcpy(settings.wifi_ssid, new_ssid, sizeof settings.wifi_ssid);
        strlcpy(settings.wifi_pass, new_pass, sizeof settings.wifi_pass);
        settings_save();
        portal_set_wifi_state(PORTAL_WIFI_OK);
        // the hotspot stays up while the screen refreshes, so the page can show the new address
        show_page_address();
        wifi_stop_hotspot();
    }
    vTaskDelay(pdMS_TO_TICKS(300)); // let the last reply go out
    portal_stop();
    wifi_off();
    power_allow_light_sleep(true);
    return settings_have_wifi() && settings_have_google();
}

void setup_show_paused(void)
{
    const char *const lines[] = {"Setup isn't finished yet.", "Press a button, or reset the board, to continue."};
    show("PaperCalendar", lines, 2, NULL);
}
