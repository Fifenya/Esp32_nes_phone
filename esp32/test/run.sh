#!/bin/sh
# Запуск из любой папки: sh esp32/test/run.sh
set -e
M=$(cd "$(dirname "$0")/../main" && pwd)
T=$(cd "$(dirname "$0")" && pwd)
OUT=$(mktemp -d)
cc -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$M" \
   "$T/test_host.c" "$M/gfx.c" "$M/ui.c" "$M/rom.c" -o "$OUT/t"
c++ -std=gnu++17 -Wall -fsanitize=address,undefined -I"$M" "$T/emu_test.cpp" -o "$OUT/e"
# Sega Mega Drive
W=$T/../components/gwenesis
INC="-I$M -I$M/sms $(for d in bus cpus/M68K io savestate sound vdp; do printf ' -I%s' "$W/src/$d"; done)"
for f in "$W"/src/*/*.c "$W"/src/cpus/M68K/m68kcpu.c "$W/stubs.c"; do
  cc -std=gnu11 -w -Werror=implicit-function-declaration -Werror=implicit-int -Werror=int-conversion -Werror=incompatible-pointer-types -O1 $INC -c "$f" -o "$OUT/g_$(basename "$f" .c).o"
done
c++ -std=gnu++17 -Wall -O1 $INC -c "$W/src/sound/z80inst.cpp" -o "$OUT/g_z80.o"
cc -std=gnu11 -Wall -Werror -O1 $INC -c "$M/gen.c" -o "$OUT/g_gen.o"
cc -std=gnu11 -Wall -O1 $INC -c "$T/gen_test.c" -o "$OUT/g_test.o"
c++ "$OUT"/g_*.o -o "$OUT/g"
cd "$OUT" && ./t "$@" && ./e && ./g
echo "$OUT"
