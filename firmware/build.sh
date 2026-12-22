#!/bin/sh
# Build K-FW11 -> kfw11.bin (bare-metal Cortex-M3, XIP overlay at 0x8200)
# Produces the raw binary payload. Packing it into a flashable update image
# requires the radio's own stock firmware base (not redistributed) — see README.
set -e
cd "$(dirname "$0")"

CC=${CC:-arm-none-eabi-gcc}
OBJCOPY=${OBJCOPY:-arm-none-eabi-objcopy}

"$CC" -mcpu=cortex-m3 -mthumb -Os -nostdlib -nostartfiles \
    -ffreestanding -T link3.ld \
    main.c hal.c fb.c display.c ui.c input.c radio.c radio_fsk.c clk.c \
    apps/vfo.c apps/menu.c apps/msg.c -o kfw11.elf
"$OBJCOPY" -O binary kfw11.elf kfw11.bin

SIZE=$("$OBJCOPY" -h kfw11.elf | awk '/\.text/{print strtonum("0x"$3)}' 2>/dev/null || true)
echo "built kfw11.bin ($(wc -c < kfw11.bin) bytes)"
