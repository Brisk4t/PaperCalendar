idf_component_register(SRCS "google.c" INCLUDE_DIRS "include"
                       REQUIRES calendar storage PRIV_REQUIRES esp_http_client mbedtls esp_hw_support esp_rom)
