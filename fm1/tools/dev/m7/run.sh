#!/bin/bash
# The engines' load on a Cortex-M7 (the Drumboy Pro's, a Daisy's, a Teensy 4's), by instructions:
#   FM1_BASE=... tools/dev/m7/run.sh [MHZ]
# Needs gcc-arm-none-eabi, libnewlib-arm-none-eabi and qemu-system-arm. A real chip does some 0.7 to 1 instruction a cycle here: divide by that.
set -e
H=$(cd "$(dirname "$0")" && pwd); O=$(mktemp -d); MHZ=${1:-550}
arm-none-eabi-gcc -O2 -ffast-math -mcpu=cortex-m7 -mthumb -mfpu=fpv5-sp-d16 -mfloat-abi=hard -fsingle-precision-constant -DPLAT_HOST -w \
  -I"$FM1_BASE/include" -nostartfiles --specs=rdimon.specs -T"$H/link.x" "$H/bench.c" "$H/../../../app/zip_frames.c" -o "$O/a.elf" -lm
timeout 300 qemu-system-arm -M mps2-an500 -cpu cortex-m7 -icount shift=0 -semihosting -nographic -kernel "$O/a.elf" </dev/null > "$O/out.txt"
python3 "$H/table.py" "$O/out.txt" "$MHZ"
rm -r "$O"
