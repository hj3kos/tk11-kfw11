# K-FW11 — custom bare-metal firmware for the Quansheng TK11

K-FW11 is an independent, from-scratch bare-metal firmware for the
**Quansheng TK11** handheld radio (AP8048 Cortex-M3 + BK4829 FM transceiver),
written in plain C with no SDK and no RTOS.

It is loaded through the stock serial bootloader as an overlay image and
currently implements a working dual-VFO FM transceiver plus AirCopy TEXT
messaging.

## Features (validated on hardware)

- **Dual VFO** — VFO-A / VFO-B shown simultaneously, `*` marks the active one,
  frequency display with 100 Hz resolution (`146.5225`)
- **Per-VFO PTT** — PTT-A transmits on VFO-A's frequency, PTT-B on VFO-B's;
  release returns to the active VFO
- **Keypad tuning** — tap = one 2.5 kHz step, hold ≈3 s = auto-repeat
- **Status bar** — battery level (SARADC), mode, and signal-strength bars
- **MSG app** — AirCopy TEXT messaging over the BK4829 FSK modem
  ("NAME:TEXT" 72-byte packets): message list, view, multi-tap editor,
  canned quick messages, delete
- **Menu** — single-item menu (MSG) with original envelope icon
- **Squelch tail + TX/RX sequencing** — ported from the `kern` project's
  BK4829 driver (PA ramp, LDO TX, SYS_POWER_TX, mic/AF routing)
- **Custom UI** — original fonts only (see [CREDITS](CREDITS.md))

See [docs/technical-notes.md](docs/technical-notes.md) for protocol details,
the RX FIFO fix, flash map, and known issues.

## Hardware notes (summary)

- BK4829 RF chip is driven by a 3-wire bitbang bus; full init table and
  TX/RX sequences are in `firmware/kfw11.c` / `firmware/bkcfg.h`.
- Both PTT buttons share analog node **GPIOB24** read through **SARADC
  channel 7** (resistor ladder): rest ≈ `0xFFF`, PTT-A ≈ `0x530`,
  PTT-B ≈ `0x00C` (12-bit). Note: USB cable load shifts PTT-A's reading.
- Side keys (lat1/lat2) are dedicated keypad rows **GPIOB20/B21**.
- LCD is an ST7567-like 128×64 panel on SPI bitbang; column addressing
  needs a +2 px offset.
- CPU runs at ~4 MHz until the PLL init is implemented — everything is
  cycle-counted accordingly.

## Repository layout

```
firmware/
  main.c          boot, board init, cooperative event loop
  hal.c/.h        GPIO bitband, delays, SARADC, SysTick (DWT timebase)
  fb.c/.h         128x64 column-major framebuffer + drawing primitives
  font5x7.h       5x7 bitmap font (authored for K-FW11)
  font3x5.h       3x5 bitmap font (authored for K-FW11)
  display.c/.h    shadow framebuffer + column-run diff LCD flush
  input.c/.h      keypad matrix scanner + debounce -> event queue
  radio.c/.h      BK4829 FM init/tune/PLL (dual chip)
  radio_fsk.c/.h  BK4829 FSK modem service (AirCopy TEXT, hard real-time)
  ui.c/.h         VFO screen + menu screen renderers
  apps/           app model: vfo.c, menu.c, msg.c
  bkcfg.h         BK4829 register init table
  link3.ld        linker script (XIP overlay at 0x8200)
  build.sh        build script
  pack_kfw11.py   overlay packer for the bootloader update protocol
docs/
  technical-notes.md   protocol/flash/debug field notes
```

## Building

The firmware compiles to a bare-metal Cortex-M3 image:

```sh
cd firmware && ./build.sh    # -> kfw11.bin + kfw11.elf
python3 pack_kfw11.py        # -> kfw11_packed.bin (bootloader image)
```

Requires an ARM GCC toolchain (`arm-none-eabi-gcc`, `-mcpu=cortex-m3 -mthumb`).

**Flashing:** the radio enters its serial bootloader by holding **both PTT
buttons while powering on**, then exposes a CDC-ACM serial port
(`/dev/ttyUSB0`, 38400 baud). K-FW11 is deployed as an overlay image through
the bootloader's firmware-update protocol; producing the packed image
requires the radio's own stock firmware as a base, which is **not
included** in this repository. See `docs/technical-notes.md` for the
partial-flash procedure and the `nbytes ≥ 0x200 + binsize` rule.

## License

MIT — see [LICENSE](LICENSE). All fonts and icons are original
see [CREDITS](CREDITS.md).

*Unofficial project. Not affiliated with Quansheng. Flash at your own risk.*
