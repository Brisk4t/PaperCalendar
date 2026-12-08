#include "settings.h"

#include <string.h>

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

// Bump only if existing fields move: old settings are then dropped
#define SETTINGS_KEY "settings1"

const char *const action_names[ACTION_COUNT] = {"Nothing",     "Next page", "Previous page", "Today", "Zoom in",
                                                "Zoom out",    "Sync now",  "Setup",         "Day view", "3-day view",
                                                "Week view",   "2-week view", "Month view", "Cycle calendars", "Cycle accounts"};

settings_t settings;

static const settings_t defaults = {
    .tz = "UTC0",
    .view = 2, // week
    .refresh_min = 30,
    .quiet_from = 1,
    .quiet_to = 6,
    .button_pins = {-1, -1},
    .actions = {{ACTION_NEXT, ACTION_PREV, ACTION_TODAY}, {ACTION_ZOOM_OUT, ACTION_ZOOM_IN, ACTION_REFRESH}},
};

void settings_load(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    nvs_handle_t h;
    size_t size = sizeof settings;
    settings = defaults;
    memcpy(settings.color_styles, cal_default_styles, sizeof settings.color_styles);
    if (nvs_open("papercal", NVS_READONLY, &h) != ESP_OK) return;
    // a shorter blob comes from an older version; the rest keeps its defaults
    if (nvs_get_blob(h, SETTINGS_KEY, &settings, &size) != ESP_OK) ESP_LOGW("settings", "none saved");
    nvs_close(h);
    if (settings.old_refresh_token[0]) {
        strlcpy(settings.accounts[0].refresh_token, settings.old_refresh_token, sizeof settings.accounts[0].refresh_token);
        settings.old_refresh_token[0] = 0;
        settings_save();
    }
}

int settings_account_count(void)
{
    int n = 0;
    while (n < MAX_ACCOUNTS && settings.accounts[n].refresh_token[0]) n++;
    return n;
}

void settings_save(void)
{
    nvs_handle_t h;
    ESP_ERROR_CHECK(nvs_open("papercal", NVS_READWRITE, &h));
    esp_err_t err = nvs_set_blob(h, SETTINGS_KEY, &settings, sizeof settings);
    if (err == ESP_OK) err = nvs_commit(h);
    if (err != ESP_OK) ESP_LOGE("settings", "save failed: %s", esp_err_to_name(err));
    nvs_close(h);
}
