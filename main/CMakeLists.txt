idf_component_register(SRCS app_main.c board.c game.c ui.c audio.c
    INCLUDE_DIRS "." EMBED_FILES voice.bin
    PRIV_REQUIRES esp_lcd esp_lcd_touch esp_lcd_touch_gt1151 esp_codec_dev esp_adc esp_timer nvs_flash esp_psram
                  esp_driver_i2c esp_driver_i2s esp_driver_gpio esp_driver_uart)
target_compile_options(${COMPONENT_LIB} PRIVATE -O2 -ffast-math)
