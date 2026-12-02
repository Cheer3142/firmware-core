idf_component_register(
    SRCS "main.cpp"
         "epaper.cpp"
         "ext_watchdog.cpp"
         "faces.cpp"
         "fonts_large.c"
         "frontlight.cpp"
         "readings.cpp"
         "sensors.cpp"
         "settings.cpp"
         "touch.cpp"
         "trend.cpp"
         "ui.cpp"
         "ui_model.cpp"
    INCLUDE_DIRS "."
    REQUIRES airgradient-common
             airgradient-gpio
             airgradient-sensors
             airgradient-serial
             airgradient-watchdog
             esp_driver_gpio
             esp_driver_i2c
             esp_driver_ledc
             esp_driver_spi
             esp_driver_uart
             esp_timer
             nvs_flash
             sensirion-gas-index-algorithm
             u8g2
)
