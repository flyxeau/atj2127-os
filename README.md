# atj2127-os

Bare-metal code for a no-name AliExpress MP3/MP4 player built around the
Actions Semiconductor **ATJ2127** (MIPS32). Colour 128x160 screen, click wheel
with M / ◀ / ▶ / ⏯, firmware from around 2012.

The goal is a small custom OS for it. Right now everything is loaded over USB
into RAM through the boot ROM's ADFU mode and runs from there. **Nothing is
written to flash** and the stock firmware stays untouched: unplug, power-cycle,
and the player boots its original firmware as usual.

> Petit projet perso : faire tourner mon propre code sur un vieux lecteur MP4
> chinois. Pour l'instant tout tourne en RAM, le firmware d'origine n'est jamais
> modifié.

## Status

Working (tested on the real device):

- ADFU client in Python: identify, read/write RAM, switch to the `adfus`
  server, exec payloads and read back their result
- read-only NAND access: boot records, LFI firmware chain, raw pages
- LCD init + drawing (ST7735S, RGB565), tiny 3x5 bitmap font
- key driver for all five buttons, debounced
- `os.c`: a menu with a few toy apps (colour test, key tester, info screen)

Next, roughly in that order:

1. audio out (DAC / codec)
2. reading the filesystem on NAND (FTL)
3. interrupts and a timer instead of busy loops
4. a boot path that doesn't need the PC. That's the only step that would
   write flash, so it comes last, after a full backup.

## Hardware

See [docs/hardware.md](docs/hardware.md) for the details. Short version:

| | |
|---|---|
| SoC | Actions ATJ2127 (GL5110), MIPS32 (stock fw uses MIPS16) |
| RAM | 0xbfc00000, 256 KiB window |
| Screen | ST7735S-class, 128x160 RGB565, 8080 8-bit via the EXTMEM port |
| NAND | Intel 89 88 24 4B A9 84, 64 Gbit MLC, 8 KiB pages |
| USB | normal 10d6:1101 (mass storage), ADFU 10d6:10d6 |

## Quick start

You need:

- Homebrew `llvm` and `lld` (`brew install llvm lld`)
- Python 3 with `pyusb` and libusb (`brew install libusb`, `pip install -r requirements.txt`)
- a clone of [actions_flash](https://github.com/ilyakurdyukov/actions_flash)
  in `vendor/actions_flash` (see below)

```sh
git clone https://github.com/ilyakurdyukov/actions_flash vendor/actions_flash
python3 -m venv .venv && .venv/bin/pip install -r requirements.txt

tools/build_payloads.sh adfus os
```

Put the player in ADFU mode: switch it off, hold **Power** and plug the USB
cable. It should show up as `10d6:10d6` (`system_profiler SPUSBDataType` or
`lsusb`). Then:

```sh
DYLD_LIBRARY_PATH=/opt/homebrew/lib .venv/bin/python tools/run.py --boot build/os.bin
```

`--boot` loads `adfus` first and switches to it, then loads and runs the
payload, all in one USB session. Without `--boot`, `run.py` assumes `adfus`
is already running. On Linux drop the `DYLD_LIBRARY_PATH` bit (and you may
need a udev rule or sudo).

In the menu: ◀ / ▶ to move, ⏯ to select, M to go back. QUITTER (or 3 minutes
without a key press) returns to the host and `run.py` prints the result.

## If it gets stuck

The player has no way to brick itself from RAM, but the USB side is touchy
(see [docs/adfu.md](docs/adfu.md)). If `adfu.py` times out or the device
vanishes from the bus: hold Power for 10-15 s until it turns off, then enter
ADFU mode again. One process per boot: `run.py --boot`, not separate calls.

## Firmware backup

Before anyone ever thinks of writing flash: [docs/backup.md](docs/backup.md)
shows how to dump your own firmware read-only.

## Layout

```
payload/        code that runs on the player
  hw.h          header-only HW layer: LCD, font, keys, watchdog, delays
  os.c          menu demo
  lcdtest.c     first LCD test (standalone, no hw.h)
  probes/       old key-hunting probes, not maintained
tools/
  adfu.py       ADFU client (RAM only, no flash commands on purpose)
  run.py        load + exec a payload
  nand.py       read-only NAND reader
  build_payloads.sh
  run_keytest*.py   host side of the probes
docs/
```

## About actions_flash

The payloads link against `start.s` and `simple.ld` from
[ilyakurdyukov/actions_flash](https://github.com/ilyakurdyukov/actions_flash),
and the `adfus` USB server and `nandread` NAND reader are built straight from
its `payload/` sources. `build_payloads.sh` looks for any source it doesn't
find in `payload/` under `vendor/actions_flash/payload/`. None of that code is
included here; clone it yourself, it is under its own terms. `nand.py` is a
Python port of the read side of its `actions_dump.c`.

## Credits / prior art

- [ilyakurdyukov/actions_flash](https://github.com/ilyakurdyukov/actions_flash):
  adfus, nandread, fwhelper. Without it this would have taken months.
- Rockbox [utils/atj2137](https://github.com/Rockbox/rockbox/tree/master/utils/atj2137)
  (atjboottool, adfuload) for the ATJ213x side of things
- [timschmidt/yoton-rockbox](https://github.com/timschmidt/yoton-rockbox):
  ADFU notes for the ATJ2157
- [Suber/PD196_ATJ2127](https://github.com/Suber/PD196_ATJ2127): the Actions
  US212A SDK, register names
- [reverse2682701/ruizu-x02-rev](https://gitlab.com/reverse2682701/ruizu-x02-rev)

## License

MIT for the code in this repo, see [LICENSE](LICENSE). That doesn't cover the
actions_flash sources it builds against, nor the stock firmware (don't commit
dumps, they're in `.gitignore` for a reason).
