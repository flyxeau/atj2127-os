# Hardware notes

Everything here was checked on my unit. Other players with the same chip will
differ in wiring (screen, keys), so don't take the pin numbers as gospel for
yours.

## The player

Cheap AliExpress MP3/MP4, no brand. Colour screen, click wheel with four keys
(M, ◀, ▶, ⏯) plus a Power button on the side. Files on the user partition are
dated 2012. The stock firmware reports itself as v1.101.10.

## SoC

Actions Semiconductor **ATJ2127**, internal name GL5110. MIPS32 core; the stock
firmware is mostly MIPS16 code. ADFU identify answers `\0CADFUD` followed by
chip id `0x10d6`.

The register names in `hw.h` come from the US212A SDK
([Suber/PD196_ATJ2127](https://github.com/Suber/PD196_ATJ2127)), which targets
this chip.

### Memory map (the bits I use)

| Address | What |
|---|---|
| 0xbfc00000 | on-chip RAM, 256 KiB window. The first 96 KiB read back as 0 through READRAM |
| 0xbfc18000 | where `adfus` (the USB server payload) is loaded |
| 0xbfc1a000 | 40 KiB framebuffer while `os.c` runs (adfus only uses this area during transfers) |
| 0xbfc1e000 | where small payloads are loaded and run |
| 0xbfc24000 | where `os.bin` is loaded (up to 64 KiB) |
| 0xbfc34000-0xbfc38000 | don't use: something keeps writing around 0xbfc35900-0xbfc36000 while a payload runs (it showed up as a striped band on screen) |
| 0xbfc3fe00 | top of the `adfus` stack |
| 0xc0020034 | BATADC_DATA, battery (0x51 = 3.30 V ... 0x68 = 3.85 V per the SDK) |
| 0xc012000c / 10 | RTC hour/min/sec and year/month/day |
| 0xc0000000 | MRCR (module reset) |
| 0xc0000008 | CLKENCTL |
| 0xc0020054 | PMU SYSTEM_CTL_RTCVDD (Power key on bit 31) |
| 0xc0090000 | GPIO A/B and MFP (pin mux) |
| 0xc00d0000 | LCD controller (LCDC_BASE) |
| 0xc012001c | watchdog control |

`simple.ld` from actions_flash caps a payload at 8 KiB (0x2000), so bigger
payloads use `payload/payload.ld` (64 KiB). `os.bin` is about 55 KiB, most of
it fonts. The `.bss` is not in the image, `os.c` clears it itself.

The 0x9fc00000 mirror of RAM works too; `adfu.py` accepts both.

### Watchdog

Set bit 0 of 0xc012001c regularly or the chip resets. `hw.h` does it in
`delay_ms()`, so anything that waits through it is covered. Long loops that
don't call `delay_ms()` need their own `wd()`.

## LCD

ST7735S-class controller, 128x160, RGB565 (`3A 05`), MADCTL `0xC8`.

It sits on an 8080-style 8-bit bus driven through the **EXTMEM** port of the
LCD controller, not the LCD controller's own RGB path:

| Register | Offset | Use |
|---|---|---|
| EXTMEM_CTL | 0xc00d0008 | bit 0 = RS (0 cmd, 1 data), bits 29-31 = CE select, 5 = CE4 (the panel) |
| EXTMEM_CLKCTL | 0xc00d000c | set to 0 |
| EXTMEM_DATA | 0xc00d0010 | write a byte = one WR strobe |

Pins:

| Signal | Pin |
|---|---|
| RST | GPIO_A0 |
| CS | GPIO_A15 (driven by hand in addition to CE4) |
| Backlight | GPIO_A16. Stock firmware uses PWM, I just drive it high |
| EM_RDB | A10 |
| EM_WRB | A11 |
| EM_RS | A12 |
| D0..D7 | A23..A30 |

The MFP values are in `lcd_mfp()` in `payload/hw.h`. Clocks: CLKENCTL bits 0
and 8, MRCR bit 7 out of reset, LCDCLKCTL low bits cleared.

The init sequence is copied byte for byte from the stock `DRV_LCD.DRV`, offset
0x2a1c. Format: `0xfd` = next byte is a command, `0xfe` = delay in ms given by
the next byte, `0xff` = end, anything else is a data byte.

Pixel writes: set the window with 0x2a/0x2b, 0x2c, then push high byte / low
byte per pixel. No DMA yet, a full-screen fill is visibly slow-ish but fine.

## Keys

All active low with internal pull-ups, except Power.

| Key | How |
|---|---|
| M | GPIO_A1 |
| ▶ | GPIO_A31 |
| ◀ | GPIO_B21. Needs MFP_CTL3 (0xc0090038) bits 13-14 = 1 to be a GPIO |
| ⏯ | matrix: drive A31 low as output, read B21 |
| Power | PMU SYSTEM_CTL_RTCVDD (0xc0020054) bit 31, high = pressed |

⏯ only reads correctly when neither ◀ nor ▶ is held, `keys_raw()` skips the
matrix phase in that case. The SDK reads keys through an LRADC resistor ladder;
this board doesn't use it (that's what the first probe in `payload/probes`
was looking for, in vain). Wiring was confirmed against the stock `KEY.DRV`.

On my unit the ◀ contact is worn and needs a hard press. If one key seems
dead, test it with the TOUCHES app before blaming the code.

## NAND

| | |
|---|---|
| ID | 89 88 24 4B A9 84 (Intel) |
| Size | 64 Gbit MLC on CE0 |
| Page | 8 KiB |
| Block | 256 pages |

Layout as seen by `tools/nand.py`:

- mbrec reads fine
- brec0 and brec1 are identical, checksum OK
- firmware (LFI) size 0x13C4600 bytes
- the LFI chain is 20 blocks of 2 MiB: two copies of the firmware back to back

The unpacked firmware has 120 files: `KERNEL.DRV`, `DRV_LCD.DRV`, `KEY.DRV`,
19 `.AP` apps, 19 `.AL` codec libraries, `.STY` theme files and a
`CONFIG.TXT` in GBK encoding.

The mass storage side claims ~16.9 GB while the chip on CE0 is 8 GB. I haven't
checked the other chip enables, but a fake-capacity unit wouldn't surprise
anyone.

## USB

| Mode | VID:PID | Notes |
|---|---|---|
| normal | 10d6:1101 | mass storage, "USB DISK FOB 2.0" |
| ADFU (boot ROM) | 10d6:10d6 | vendor class ff/ff/ff, bulk OUT 0x02, IN 0x81, 512 B packets |

To get into ADFU: player off, hold Power, plug USB.

This is **not** the same as the ATJ213x handled by Rockbox's
`utils/atj2137/adfuload` (10d6:ff96, EP 0x01/0x82), so those tools won't talk
to it as-is. Protocol details in [adfu.md](adfu.md).

## Toolchain

Homebrew `llvm` + `lld`, no GCC cross toolchain needed:

```
clang --target=mipsel-none-elf -march=mips32r2 -mno-abicalls -fno-pic -msoft-float -G0 -Os
ld.lld -m elf32ltsmip -T simple.ld -z notext --defsym IMAGE_START=0xbfc1e000
llvm-objcopy -O binary -R .bss
```

`-G0` matters: without it clang puts small data in `.sdata` relative to `$gp`,
which nothing sets up.
