# Sega Mega Drive (ядро Gwenesis)
file(GLOB_RECURSE srcs "src/*.c" "src/*.cpp")
if(IDF_TARGET STREQUAL "esp32")
    # без PSRAM таблицам FM-синтеза не хватает памяти: вместо YM2612 заглушка
    list(FILTER srcs EXCLUDE REGEX "ym2612\\.c$")
    list(APPEND srcs "ym2612_stub.c")
    set(opt -O2)                    # -O3 не помещается в 4 МБ флеш-памяти
else()
    set(opt -O3)
endif()
idf_component_register(SRCS ${srcs} "stubs.c"
                       INCLUDE_DIRS "src/bus" "src/cpus/M68K" "src/io" "src/savestate" "src/sound" "src/vdp"
                       PRIV_INCLUDE_DIRS "../../main/sms")
component_compile_options(${opt} -w)
