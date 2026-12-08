#include "battery.h"

#include "driver/gpio.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define CHANNEL ADC_CHANNEL_0 // GPIO0
#define SAMPLES 32
#define MIN_PULLED_MV 150   // with the pull-down on: a divider holds the pin above this, an open pin drops to 0
#define MIN_BATTERY_MV 2500 // anything lower isn't a working battery

// Averaged pin voltage, -1 on errors
static int pin_mv(adc_oneshot_unit_handle_t adc, adc_cali_handle_t cali)
{
    int sum = 0, raw, mv;
    for (int i = 0; i < SAMPLES; i++) {
        if (adc_oneshot_read(adc, CHANNEL, &raw) != ESP_OK) return -1;
        sum += raw;
    }
    return adc_cali_raw_to_voltage(cali, sum / SAMPLES, &mv) == ESP_OK ? mv : -1;
}

int battery_read_mv(void)
{
    adc_oneshot_unit_handle_t adc = NULL;
    adc_cali_handle_t cali = NULL;
    adc_oneshot_unit_init_cfg_t unit = {.unit_id = ADC_UNIT_1};
    adc_oneshot_chan_cfg_t channel = {.atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT};
    adc_cali_curve_fitting_config_t fit = {
        .unit_id = ADC_UNIT_1, .chan = CHANNEL, .atten = ADC_ATTEN_DB_12, .bitwidth = ADC_BITWIDTH_DEFAULT};
    int mv = -1, pulled = -1;
    if (adc_oneshot_new_unit(&unit, &adc) == ESP_OK && adc_oneshot_config_channel(adc, CHANNEL, &channel) == ESP_OK &&
        adc_cali_create_scheme_curve_fitting(&fit, &cali) == ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(120)); // the capacitor charges slowly through the divider
        mv = pin_mv(adc, cali);
        gpio_pulldown_en(BATTERY_PIN);
        vTaskDelay(pdMS_TO_TICKS(30));
        pulled = pin_mv(adc, cali);
        gpio_pulldown_dis(BATTERY_PIN);
    }
    if (cali) adc_cali_delete_scheme_curve_fitting(cali);
    if (adc) adc_oneshot_del_unit(adc);
    ESP_LOGI("battery", "pin %d mV, %d mV with pull-down", mv, pulled);
    return pulled < MIN_PULLED_MV || mv * 2 < MIN_BATTERY_MV ? -1 : mv * 2;
}
