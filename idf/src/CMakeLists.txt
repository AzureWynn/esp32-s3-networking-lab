idf_component_register(
    SRCS "main.c" "led_strip_encoder.c"
    INCLUDE_DIRS "."
    REQUIRES console spiffs nvs_flash esp_driver_rmt esp_driver_gpio esp_psram
)
