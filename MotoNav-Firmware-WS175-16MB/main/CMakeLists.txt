set(libs "${CMAKE_CURRENT_LIST_DIR}/../libraries")
file(GLOB_RECURSE gfx "${libs}/GFX_Library_for_Arduino/src/*.cpp" "${libs}/GFX_Library_for_Arduino/src/*.c")
file(GLOB_RECURSE sensors "${libs}/SensorLib/src/*.cpp" "${libs}/SensorLib/src/*.c")
file(GLOB_RECURSE sketch "MotoNav/src/*.cpp" "MotoNav/src/*.c")
idf_component_register(SRCS "MotoNav/Entry.cpp" ${sketch} ${gfx} ${sensors}
    "${libs}/MotoNavIpcStackGuard/src/MotoNavIpcStackGuard.cpp"
    INCLUDE_DIRS "MotoNav" "${libs}/GFX_Library_for_Arduino/src" "${libs}/SensorLib/src" "${libs}/MotoNavIpcStackGuard/src"
    REQUIRES arduino app_update esp_partition bootloader_support mbedtls esp_driver_spi esp_driver_gpio esp_driver_i2c esp_lcd esp_psram esp_hw_support esp_netif esp_wifi bt esp_event)
target_compile_options(${COMPONENT_LIB} PRIVATE -fvisibility=hidden -fno-ident "-ffile-prefix-map=${CMAKE_SOURCE_DIR}=/motonav" -Wno-error -Wno-error=misleading-indentation -Wno-error=format-truncation -Wno-error=overloaded-virtual)
idf_build_set_property(LINK_OPTIONS "-Wl,--wrap=xTaskCreatePinnedToCore" APPEND)
