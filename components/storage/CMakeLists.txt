idf_component_register(SRCS "settings.c" "event_cache.c" INCLUDE_DIRS "include"
                       REQUIRES nvs_flash calendar esp_partition esp_rom)
