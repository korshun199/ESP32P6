idf_component_register(SRCS "board_ui.c" "scope_ui.c" "scope_sim.c" "menu_art.c" "scope_jp1.c" "scope_logic_jp1.c" "scope_capture_export.c" "paced.c" "ab_wire.c" "i2c_decode.c" "uart_decode.c"
    INCLUDE_DIRS "."
    REQUIRES jc4880p443c lvgl esp_lcd_st7701 esp_lcd_touch esp_lcd_touch_gt911
    PRIV_REQUIRES esp_driver_gpio esp_driver_ledc esp_driver_i2c esp_timer esp_hw_support esp_adc esp_hal_ana_conv esp_driver_parlio esp_driver_gptimer esp_driver_usb_serial_jtag vfs)
