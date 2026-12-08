#include "event_cache.h"

#include <stddef.h>

#include "cal.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_rom_crc.h"

#define MAGIC 0x43414C34 // "CAL4", bump when cal_store_t changes

typedef struct {
    uint32_t magic, size, crc;
} header_t;

static const esp_partition_t *partition(void) { return esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x40, "events"); }

// Only the used part of the store is saved
static header_t make_header(void)
{
    uint32_t size = offsetof(cal_store_t, events) + cal_store.count * sizeof(cal_event_t);
    return (header_t){MAGIC, size, esp_rom_crc32_le(0, (const uint8_t *)&cal_store, size)};
}

bool event_cache_load(void)
{
    header_t h;
    const esp_partition_t *p = partition();
    cal_store_reset(0, 0);
    if (!p || esp_partition_read(p, 0, &h, sizeof h) != ESP_OK || h.magic != MAGIC || h.size > sizeof cal_store || h.size < offsetof(cal_store_t, events)) return false;
    if (esp_partition_read(p, sizeof h, &cal_store, h.size) == ESP_OK && cal_store.count <= CAL_MAX_EVENTS) {
        header_t now = make_header();
        if (now.size == h.size && now.crc == h.crc) return true;
    }
    cal_store_reset(0, 0);
    return false;
}

void event_cache_save(void)
{
    header_t old = {0}, h = make_header();
    const esp_partition_t *p = partition();
    if (!p) return;
    esp_partition_read(p, 0, &old, sizeof old);
    if (old.magic == h.magic && old.size == h.size && old.crc == h.crc) return;
    uint32_t sectors = (sizeof h + h.size + p->erase_size - 1) / p->erase_size * p->erase_size;
    esp_err_t err = esp_partition_erase_range(p, 0, sectors);
    if (err == ESP_OK) err = esp_partition_write(p, sizeof h, &cal_store, h.size);
    if (err == ESP_OK) err = esp_partition_write(p, 0, &h, sizeof h); // last, so a cut-off write isn't trusted
    if (err != ESP_OK) ESP_LOGE("cache", "save failed: %s", esp_err_to_name(err));
}

void event_cache_clear(void)
{
    const esp_partition_t *p = partition();
    if (p) esp_partition_erase_range(p, 0, p->erase_size);
}
