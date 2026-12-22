# K-FW11 technical notes

Field notes from hardware bring-up and debugging sessions. Everything here
was validated on a real Quansheng TK11 (AP8048 + 2× BK4829/BK4819 + ST7567).

## AirCopy TEXT messaging (MSG app)

- Protocol: K5 AirCopy TEXT over the BK4829 FSK modem — 72-byte payload per
  packet, `"NAME:TEXT"` format, zero-padded to 36×16-bit FIFO words.
- Practical limits: 71 chars on-air per packet, 16 messages × 80 chars in the
  RAM ring. TX prefixes the radio name + `:` (name was hardcoded `TK11`).
- `radio_fsk_service()` must run **every** main-loop iteration — FIFO words
  arrive every ~13.3 ms and the hardware FIFO is only 8 deep.

### RX word-loss fix (the important one)

Long messages were arriving truncated (~28 of 36 words) with the tail
wrapping to the front — classic FIFO overflow. Two changes fixed it:

1. **Burst drain** — while MSG listens, `radio_fsk_service()` runs 3 passes
   per loop iteration so the 8-word FIFO can never fill during UI stalls.
2. **200 ms finalize window** — a packet is only closed after 200 ms of FIFO
   silence (was 80 ms), so a mid-packet air gap no longer truncates the tail.

Diagnostics are on the VIEW screen footer: `S= P= G= T= N=` (syncs, pkt
flags, CRC-ok, tx count, last captured word count). `N=` should read 36 for
a full packet.

## SPI NOR flash (2 MB, memory-mapped XIP + FSHC engine)

Flash map (from stock dump analysis):

| Region | Contents |
|--------|----------|
| `0x000000–0x7FFFF` | bootloader |
| `0x080000+` | application image (our overlay at `0x8200`) |
| `0x090000–0x0A0FFF` | stock channels / band calibration — **do not touch** |
| `0x1FC000` | verified-free scratch sector |
| `0x1FD000`/`0x1FE000` | verified-free — candidate NVS slots |
| `0x1FF000` | stock data — **do not touch** |

### Persistence attempt — UNSTABLE, do not ship yet

An NVS layer (append-only records, 16 B header `{magic,ver,size,seq,crc32}`
+ payload, A/B sector rotation) was implemented on top of the vendor flash
API (`SpiFlashInfoInit/Read/Write/Erase/IOCtl` from the SDK `driver.a`,
same functions tk11-fw-mixed uses successfully). Raw FSHC register poking
froze the radio instantly — the SDK path is the only viable one.

**Blocker found:** after a burst of `SpiFlashRead` calls at boot
(`nvs_load` scanning both sectors), the very next XIP data read returned
garbage → wild function-pointer call → `IBUSERR` HardFault at a random PC.
Confirmed with an exception-frame LCD dump (`isr_hang` → stacked
PC/LR/CFSR/BFAR). The fault site was always `boot_entry`'s
`app_vfo.enter` indirect call reading `.rodata` — i.e., the read itself was
corrupted, not the pointer. Working theory: FSHC engine transactions and
XIP instruction/data fetches share the flash bus and need arbitration or
RAM-resident execution during flash ops (how the stock saves channels is
still unexplored). The WIP code (fshc.c, nvs in msg.c, driver.a,
abs_regs.ld) is preserved in `git stash` — **not committed** because
driver.a is a proprietary vendor library.

## Flashing / build gotchas

- `pack_kfw11.py` produces the packed overlay; partial flash covers
  `payload[:nbytes]` where **`nbytes` must be ≥ `0x200 + binsize`**
  (0x200-byte header pad + bin size, rounded up to 256 B blocks). Too
  small = truncated `.data`/literal tail = black screen with backlight on.
- Partial flash rewrites only the app region — NVS sectors at
  `0x1FD000+` survive reflashing.
- `arm-none-eabi-gcc` lives in `../research/armgcc/bin` on the dev machine.

## Diagnostics technique worth reusing

`isr_hang` was turned into a fault screen: a naked entry captures the
exception stack frame (`{R0..R3,R12,LR,PC,xPSR}`), then draws
PC/LR/CFSR/HFSR/BFAR/MMFAR in hex via the normal framebuffer and hangs.
CFSR `0x100` = IBUSERR, `0x1` = IACCVIOL — instantly distinguishes wild
jumps from data aborts. `addr2line`/`nm` on the LR maps the caller.
