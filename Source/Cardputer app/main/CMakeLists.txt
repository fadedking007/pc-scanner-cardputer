set(CORE ${CMAKE_CURRENT_LIST_DIR}/../core)
idf_component_register(
    SRCS app_main.c board.c ble.c canvas.c color.c power.c synth.c blinker.c land.c gauges.c glass.c blaze.c
         ${CORE}/pc.c ${CORE}/ui.c ${CORE}/update.c ${CORE}/air.c ${CORE}/drive.c ${CORE}/map.c ${CORE}/saver.c ${CORE}/nav.c ${CORE}/brake.c ${CORE}/cluster.c ${CORE}/crack.c ${CORE}/fx.c ${CORE}/zomb.c
    INCLUDE_DIRS . ${CORE}
    REQUIRES bt nvs_flash app_update esp_timer esp_adc esp_driver_gpio esp_driver_i2c esp_driver_i2s esp_driver_ledc esp_driver_rmt esp_driver_spi esp_driver_usb_serial_jtag esp_rom esp_app_format)
target_compile_definitions(${COMPONENT_LIB} PRIVATE PC_COLOR)
target_compile_options(${COMPONENT_LIB} PRIVATE -O2 -Wno-format-truncation -Wno-missing-field-initializers)
