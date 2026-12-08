#include "epd.h"

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define SPI_HZ 10000000
#define SPI_CHUNK 4000
#define BUSY_TIMEOUT_MS 60000
#define MIN_REFRESH_MS 3000 // a real 4-color refresh takes far longer

static const char *TAG = "epd";
static const gpio_num_t outputs[] = {EPD_PIN_CS, EPD_PIN_SDA, EPD_PIN_SCL, EPD_PIN_RST, EPD_PIN_DC};
static spi_device_handle_t spi;
static epd_wait_cb_t wait_cb;
static uint32_t last_refresh_ms;

// Init sequence from Good Display's GDEM042F86 demo: command, length, data
static const uint8_t init_sequence[] = {
    0x06, 4, 0x0F, 0x8B, 0x9C, 0x96,                           // booster soft start
    0x00, 2, 0x2F, 0x69,                                       // panel setting
    0x01, 2, 0x07, 0xF0,                                       // power
    0x50, 1, 0x37,                                             // white border
    0x61, 4, 400 >> 8, 400 & 0xFF, 300 >> 8, 300 & 0xFF,       // resolution
    0x62, 2, 0x64, 0x53, 0x65, 4, 0x00, 0x00, 0x00, 0x00,      // gate / source start
    0x30, 1, 0x08,                                             // frame rate: automatic
    0xE9, 1, 0x01,
};

// Selects the faster waveform by forcing the temperature the controller assumes (0x5A = 90 C)
static const uint8_t fast_sequence[] = {
    0xEF, 1, 0x01, 0xF6, 1, 0x15, 0xEF, 1, 0x00, 0xE0, 1, 0x02, 0xE6, 1, 0x5A, 0xA5, 0,
};

static void send(bool is_data, const uint8_t *data, uint32_t n)
{
    gpio_set_level(EPD_PIN_DC, is_data);
    while (n) {
        uint32_t len = n > SPI_CHUNK ? SPI_CHUNK : n;
        spi_transaction_t t = {.length = len * 8, .tx_buffer = data};
        ESP_ERROR_CHECK(spi_device_polling_transmit(spi, &t));
        data += len;
        n -= len;
    }
}

static void command(uint8_t cmd, const uint8_t *data, uint32_t n)
{
    send(false, &cmd, 1);
    if (n) send(true, data, n);
}

static void run_sequence(const uint8_t *seq, size_t size)
{
    for (size_t i = 0; i < size; i += 2 + seq[i + 1]) command(seq[i], &seq[i + 2], seq[i + 1]);
}

static esp_err_t wait_idle(const char *what)
{
    int64_t start = esp_timer_get_time();
    vTaskDelay(pdMS_TO_TICKS(2));
    while (gpio_get_level(EPD_PIN_BUSY) == 0) {
        if (esp_timer_get_time() - start > BUSY_TIMEOUT_MS * 1000LL) {
            ESP_LOGE(TAG, "%s: BUSY never went high", what);
            return ESP_ERR_TIMEOUT;
        }
        wait_cb();
    }
    return ESP_OK;
}

void epd_init(epd_wait_cb_t wait)
{
    wait_cb = wait;
    // take the pins back from the deep sleep hold, starting from the levels they were held at
    gpio_set_level(EPD_PIN_RST, 1);
    gpio_config_t out = {.pin_bit_mask = BIT64(EPD_PIN_RST) | BIT64(EPD_PIN_DC), .mode = GPIO_MODE_OUTPUT};
    gpio_config_t in = {.pin_bit_mask = BIT64(EPD_PIN_BUSY), .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE};
    ESP_ERROR_CHECK(gpio_config(&out));
    ESP_ERROR_CHECK(gpio_config(&in));
    spi_bus_config_t bus = {.mosi_io_num = EPD_PIN_SDA, .sclk_io_num = EPD_PIN_SCL, .miso_io_num = -1,
                            .quadwp_io_num = -1, .quadhd_io_num = -1, .max_transfer_sz = SPI_CHUNK};
    spi_device_interface_config_t dev = {.clock_speed_hz = SPI_HZ, .spics_io_num = EPD_PIN_CS, .queue_size = 1};
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &dev, &spi));
    gpio_deep_sleep_hold_dis();
    for (size_t i = 0; i < sizeof outputs / sizeof *outputs; i++) {
        gpio_hold_dis(outputs[i]);
        gpio_sleep_sel_dis(outputs[i]); // light sleep must not float RST mid-refresh
    }
    gpio_sleep_sel_dis(EPD_PIN_BUSY);
}

static esp_err_t reset_and_init(bool fast)
{
    gpio_set_level(EPD_PIN_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(40));
    gpio_set_level(EPD_PIN_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(50));
    ESP_RETURN_ON_ERROR(wait_idle("reset"), TAG, "reset");
    run_sequence(init_sequence, sizeof init_sequence);
    command(0x04, NULL, 0); // power on
    ESP_RETURN_ON_ERROR(wait_idle("power on"), TAG, "power on");
    if (fast) {
        run_sequence(fast_sequence, sizeof fast_sequence);
        ESP_RETURN_ON_ERROR(wait_idle("fast mode"), TAG, "fast mode");
    }
    return ESP_OK;
}

esp_err_t epd_show(const uint8_t *frame, uint32_t size, bool fast)
{
    static const uint8_t zero = 0, sleep_code = 0xA5;
    ESP_RETURN_ON_ERROR(reset_and_init(fast), TAG, "init");
    command(0x10, frame, size);
    int64_t start = esp_timer_get_time();
    command(0x12, &zero, 1); // refresh
    esp_err_t err = wait_idle("refresh");
    last_refresh_ms = (esp_timer_get_time() - start) / 1000;
    command(0x02, &zero, 1); // power off
    wait_idle("power off");
    command(0x07, &sleep_code, 1); // deep sleep, left by a reset
    ESP_LOGI(TAG, "refresh took %lu ms", (unsigned long)last_refresh_ms);
    if (err == ESP_OK && last_refresh_ms < MIN_REFRESH_MS) {
        ESP_LOGE(TAG, "too fast, nothing was drawn");
        err = ESP_ERR_INVALID_RESPONSE;
    }
    return err;
}

uint32_t epd_last_refresh_ms(void) { return last_refresh_ms; }

void epd_hold_pins(void)
{
    // RST and CS stay high; a floating RST could wake the controller
    for (size_t i = 0; i < sizeof outputs / sizeof *outputs; i++) gpio_hold_en(outputs[i]);
    gpio_deep_sleep_hold_en();
}
