idf_component_register(SRCS "round_audio.cpp" INCLUDE_DIRS "include"
  EMBED_FILES "sounds/think.pcm" "sounds/work.pcm" "sounds/wait.pcm" "sounds/complete.pcm" "sounds/button.pcm"
  PRIV_REQUIRES esp_partition nvs_flash esp_driver_gpio esp_driver_i2c esp_driver_i2s esp_timer espressif__esp_codec_dev)
if(PET_VOICE_WAKE)
  target_compile_definitions(${COMPONENT_LIB} PRIVATE PET_VOICE_WAKE=1)
  target_link_libraries(${COMPONENT_LIB} PRIVATE idf::local_wake)
endif()
if(PET_CHAT_PREVIEW)
  target_compile_definitions(${COMPONENT_LIB} PRIVATE PET_CHAT_PREVIEW=1)
  # Keep the optional preview within the signed application slot.
  target_compile_options(${COMPONENT_LIB} PRIVATE -Os)
endif()

set(music_dir "${CMAKE_CURRENT_BINARY_DIR}/music")
idf_build_get_property(idf_python PYTHON)
if(PET_RESOURCES)
  target_compile_definitions(${COMPONENT_LIB} PRIVATE PET_RESOURCES=1 PET_STORAGE_V2=1)
  if(PET_MUSIC_AB)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE PET_MUSIC_AB=1)
  endif()
  add_custom_command(OUTPUT "${music_dir}/grove.pcm" "${music_dir}/breeze.pcm"
    COMMAND "${idf_python}" "${CMAKE_CURRENT_SOURCE_DIR}/sounds/render_music.py" "${music_dir}" --pcm
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/sounds/render_music.py" VERBATIM)
  foreach(track grove breeze)
    target_add_binary_data(${COMPONENT_LIB} "${music_dir}/${track}.pcm" BINARY)
  endforeach()
elseif(PET_STORAGE_V2)
  add_custom_command(OUTPUT "${music_dir}/music_layout.h" "${music_dir}/pet_audio.bin"
    COMMAND "${idf_python}" "${CMAKE_CURRENT_SOURCE_DIR}/sounds/render_music.py" "${music_dir}" --partition
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/sounds/render_music.py" VERBATIM)
  add_custom_target(music_partition DEPENDS "${music_dir}/music_layout.h" "${music_dir}/pet_audio.bin")
  add_dependencies(${COMPONENT_LIB} music_partition)
  target_compile_definitions(${COMPONENT_LIB} PRIVATE PET_STORAGE_V2=1)
  target_include_directories(${COMPONENT_LIB} PRIVATE "${music_dir}" "${pet_firmware}/components/protocol/include")
else()
  add_custom_command(OUTPUT "${music_dir}/grove.ima" "${music_dir}/breeze.ima"
    COMMAND "${idf_python}" "${CMAKE_CURRENT_SOURCE_DIR}/sounds/render_music.py" "${music_dir}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/sounds/render_music.py" VERBATIM)
  foreach(track grove breeze)
    target_add_binary_data(${COMPONENT_LIB} "${music_dir}/${track}.ima" BINARY)
  endforeach()
endif()
