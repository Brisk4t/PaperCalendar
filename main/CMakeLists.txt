idf_component_register(SRCS "main.c" "app.c" "setup_flow.c" "console.c"
                       REQUIRES epd gfx ui calendar buttons battery power net storage google portal esp_driver_usb_serial_jtag)
