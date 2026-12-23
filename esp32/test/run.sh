#!/bin/sh
# Запуск из любой папки: sh esp32/test/run.sh
set -e
M=$(cd "$(dirname "$0")/../main" && pwd)
T=$(cd "$(dirname "$0")" && pwd)
OUT=$(mktemp -d)
cc -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$M" \
   "$T/test_host.c" "$M/gfx.c" "$M/ui.c" "$M/rom.c" -o "$OUT/t"
cd "$OUT" && ./t "$@"
echo "$OUT"
