#include "buttons.h"

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#define POLL_MS 10
#define LEARN_SAMPLES 4 // polls in a row a new pin must be low

static const char *TAG = "buttons";
static QueueHandle_t queue;
static buttons_learned_cb_t learned_cb;
static int8_t pin_of[BUTTON_COUNT];
static gesture_t gesture;
static uint32_t replay; // pins still to be treated as pressed
static uint32_t stuck;  // pins low since startup, never learned

uint32_t buttons_pressed_pins(void)
{
    uint32_t low = 0;
    for (int p = 0; p < 32; p++) {
        if ((BUTTON_SCAN_PINS >> p & 1) && gpio_get_level(p) == 0) low |= 1u << p;
    }
    return low;
}

// Assigns a newly pressed pin to the first free button
static void learn(uint32_t low)
{
    static uint32_t candidate;
    static int seen;
    for (int i = 0; i < BUTTON_COUNT; i++) {
        if (pin_of[i] >= 0) low &= ~(1u << pin_of[i]);
    }
    low &= BUTTON_WAKE_PINS & ~stuck;
    if (low == 0 || low != candidate) {
        candidate = low;
        seen = 0;
        return;
    }
    if (++seen < LEARN_SAMPLES) return;
    int slot = pin_of[0] < 0 ? 0 : 1, pin = __builtin_ctz(low);
    if (pin_of[slot] >= 0) return;
    pin_of[slot] = pin;
    ESP_LOGI(TAG, "learned button %c = GPIO%d", 'A' + slot, pin);
    if (learned_cb) learned_cb(pin_of);
}

static void task(void *arg)
{
    int replay_polls = 4; // long enough to pass the debounce
    while (true) {
        uint32_t low = buttons_pressed_pins();
        if (replay_polls > 0) {
            replay_polls--;
            low |= replay;
        }
        stuck &= low;
        if (pin_of[0] < 0 || pin_of[1] < 0) learn(low);

        bool down[BUTTON_COUNT];
        for (int i = 0; i < BUTTON_COUNT; i++) down[i] = pin_of[i] >= 0 && (low >> pin_of[i] & 1);
        button_event_t ev;
        ev.kind = gesture_update(&gesture, down, esp_timer_get_time() / 1000, &ev.button);
        if (ev.kind != GESTURE_NONE) xQueueSend(queue, &ev, 0);
        vTaskDelay(pdMS_TO_TICKS(POLL_MS));
    }
}

void buttons_start(const int8_t pins[BUTTON_COUNT], uint32_t woke_by, buttons_learned_cb_t learned)
{
    gpio_config_t io = {.pin_bit_mask = BUTTON_SCAN_PINS, .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE};
    ESP_ERROR_CHECK(gpio_config(&io));
    // keep the pull-ups active in light sleep too
    for (int p = 0; p < 32; p++) {
        if (BUTTON_SCAN_PINS >> p & 1) gpio_sleep_sel_dis(p);
    }
    esp_rom_delay_us(50);
    buttons_set_pins(pins);
    learned_cb = learned;
    replay = woke_by;
    stuck = buttons_pressed_pins() & ~woke_by;
    queue = xQueueCreate(8, sizeof(button_event_t));
    xTaskCreate(task, "buttons", 3072, NULL, 10, NULL);
}

void buttons_set_pins(const int8_t pins[BUTTON_COUNT])
{
    for (int i = 0; i < BUTTON_COUNT; i++) pin_of[i] = pins[i];
}

bool buttons_get(button_event_t *ev, uint32_t wait_ms) { return xQueueReceive(queue, ev, pdMS_TO_TICKS(wait_ms)); }

bool buttons_idle(void) { return gesture_idle(&gesture) && uxQueueMessagesWaiting(queue) == 0; }

uint32_t buttons_wake_mask(void)
{
    uint32_t mask = 0;
    for (int i = 0; i < BUTTON_COUNT; i++) {
        // a pin still unknown: listen on all of them
        mask |= pin_of[i] >= 0 ? 1u << pin_of[i] : BUTTON_WAKE_PINS;
    }
    return mask & BUTTON_WAKE_PINS & ~buttons_pressed_pins();
}
