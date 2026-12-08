idf_component_register(SRCS "portal.c" INCLUDE_DIRS "include" EMBED_TXTFILES "index.html"
                       REQUIRES storage PRIV_REQUIRES esp_http_server net google buttons)
