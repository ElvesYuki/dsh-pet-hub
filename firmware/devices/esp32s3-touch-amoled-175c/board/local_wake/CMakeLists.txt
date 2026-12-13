idf_component_register(SRCS "wake_model.cpp" INCLUDE_DIRS "."
  REQUIRES espressif__esp-sr PRIV_REQUIRES esp_partition)
target_include_directories(${COMPONENT_LIB} PRIVATE "${pet_firmware}/components/protocol/include"
  "${CMAKE_CURRENT_BINARY_DIR}")
idf_build_get_property(wake_python PYTHON)
idf_build_get_property(wake_build BUILD_DIR)
set(wake_model "${wake_build}/srmodels/srmodels.bin")
set(wake_digest "${CMAKE_CURRENT_BINARY_DIR}/wake_model_digest.h")
add_custom_command(OUTPUT "${wake_digest}"
  COMMAND "${wake_python}" "${CMAKE_CURRENT_SOURCE_DIR}/model_digest.py" "${wake_model}" "${wake_digest}"
  DEPENDS "${wake_model}" "${CMAKE_CURRENT_SOURCE_DIR}/model_digest.py" VERBATIM)
add_custom_target(local_wake_digest DEPENDS "${wake_digest}")
add_dependencies(local_wake_digest srmodels_bin)
add_dependencies(${COMPONENT_LIB} local_wake_digest)
