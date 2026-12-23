#!/bin/sh
# Запуск из любой папки: sh esp32/test/run.sh
set -e
M=$(cd "$(dirname "$0")/../main" && pwd)
T=$(cd "$(dirname "$0")" && pwd)
OUT=$(mktemp -d)
cc -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$M" \
   "$T/test_host.c" "$M/gfx.c" "$M/ui.c" "$M/rom.c" -o "$OUT/t"
c++ -std=gnu++17 -Wall -fsanitize=address,undefined -I"$M" "$T/emu_test.cpp" -o "$OUT/e"
cd "$OUT" && ./t "$@" && ./e
echo "$OUT"
