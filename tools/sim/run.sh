#!/bin/sh
# Usage: tools/sim/run.sh [output folder]. Needs one firmware build first (it fetches the QR component).
set -e
root=$(cd "$(dirname "$0")/../.." && pwd)
out=${1:-$root/build/sim}
mkdir -p "$out"
qr=${QR_DIR:-$root/managed_components/espressif__qrcode}
gcc -g -O1 -Wall -Wextra -Wno-unused-parameter -Wno-format-truncation -fsanitize=address,undefined -I"$root/components/gfx/include" -I"$root/components/calendar/include" \
    -I"$root/components/ui/include" -I"$root/components/ui" -I"$root/components/buttons/include" -I"$root/components/battery/include" -I"$qr" \
    "$root"/components/gfx/*.c "$root"/components/calendar/*.c "$root"/components/ui/*.c \
    "$root/components/buttons/gesture.c" "$root/components/battery/battery_curve.c" "$qr/qrcodegen.c" "$root/tools/sim/sim.c" -o "$out/sim"
"$out/sim" "$out"
python3 "$root/tools/sim/ppm2png.py" "$out"
