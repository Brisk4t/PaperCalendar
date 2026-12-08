#include "power.h"

#include "buttons.h"
#include "driver/gpio.h"
#include "driver/usb_serial_jtag.h"
#include "epd.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static bool light_sleep_ok;

wake_t power_wake_reason(uint32_t *button_pins)
{
    uint32_t causes = esp_sleep_get_wakeup_causes();
    *button_pins = 0;
    if (causes & BIT(ESP_SLEEP_WAKEUP_GPIO)) {
        *button_pins = esp_sleep_get_gpio_wakeup_status();
        return WAKE_BUTTON;
    }
    return causes & BIT(ESP_SLEEP_WAKEUP_TIMER) ? WAKE_TIMER : WAKE_COLD;
}

bool power_on_usb(void) { return usb_serial_jtag_is_connected(); }

void power_allow_light_sleep(bool allow) { light_sleep_ok = allow; }

void power_panel_wait(void)
{
    // light sleep would drop USB, and cut button gestures short
    if (!light_sleep_ok || power_on_usb() || !buttons_idle()) {
        vTaskDelay(pdMS_TO_TICKS(10));
        return;
    }
    uint32_t pins = buttons_wake_mask();
    for (int p = 0; p < 32; p++) {
        if (pins >> p & 1) gpio_wakeup_enable(p, GPIO_INTR_LOW_LEVEL);
    }
    gpio_wakeup_enable(EPD_PIN_BUSY, GPIO_INTR_HIGH_LEVEL);
    esp_sleep_enable_gpio_wakeup();
    esp_sleep_enable_timer_wakeup(30 * 1000000ULL);
    esp_light_sleep_start();
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    for (int p = 0; p < 32; p++) {
        if (pins >> p & 1) gpio_wakeup_disable(p);
    }
    gpio_wakeup_disable(EPD_PIN_BUSY);
    vTaskDelay(pdMS_TO_TICKS(20)); // lets the button task see what woke us
}

void power_deep_sleep(uint32_t seconds)
{
    uint32_t pins = buttons_wake_mask();
    ESP_LOGI("power", "deep sleep for %lu s, wake pins 0x%lx", (unsigned long)seconds, (unsigned long)pins);
    vTaskDelay(pdMS_TO_TICKS(20));
    epd_hold_pins();
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    if (pins) ESP_ERROR_CHECK(esp_sleep_enable_gpio_wakeup_on_hp_periph_powerdown(pins, ESP_GPIO_WAKEUP_GPIO_LOW));
    if (seconds) esp_sleep_enable_timer_wakeup(seconds * 1000000ULL);
    esp_deep_sleep_start();
}
