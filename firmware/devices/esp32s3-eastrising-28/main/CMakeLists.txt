set(er_vendor "${CMAKE_BINARY_DIR}/er_vendor")
idf_component_register(SRCS "display_trial.cpp" "display_io.cpp" "trial_touch.cpp" "${er_vendor}/LCD.cpp"
    INCLUDE_DIRS "." "${er_vendor}"
    PRIV_REQUIRES esp_driver_gpio esp_driver_ledc esp_driver_i2c esp_timer esp_rom)
