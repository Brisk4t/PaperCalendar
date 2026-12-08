// Keeps cal_store in flash, so paging and zooming after a wake don't need Wi-Fi.
#pragma once
#include <stdbool.h>

bool event_cache_load(void);
void event_cache_save(void); // skips the write if nothing changed
void event_cache_clear(void);
