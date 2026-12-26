# Sega Mega Drive: нужна внешняя ОЗУ, поэтому собирается только для ESP32-S3
if(NOT IDF_TARGET STREQUAL "esp32s3")
    idf_component_register()
    return()
endif()
file(GLOB_RECURSE srcs "src/*.c" "src/*.cpp")
idf_component_register(SRCS ${srcs} "stubs.c"
                       INCLUDE_DIRS "src/bus" "src/cpus/M68K" "src/io" "src/savestate" "src/sound" "src/vdp"
                       PRIV_INCLUDE_DIRS "../../main/sms")
component_compile_options(-O3 -w)
