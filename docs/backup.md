# Backing up the stock firmware

Do this before you ever consider writing flash. Everything here is read-only:
`nandread` (from actions_flash) only issues NAND read / reset / set-features
commands, and `tools/nand.py` has no write or erase path.

**Keep your dumps to yourself.** The firmware is Actions' / the vendor's code,
and the dump may contain stuff from your user partition. `dumps/` and `fw/` are
in `.gitignore`; keep it that way.

## Build what's needed

```sh
tools/build_payloads.sh adfus nandread
make -C vendor/actions_flash/fwhelper
```

`nandread.c` comes from `vendor/actions_flash/payload`, `build_payloads.sh`
picks it up there.

## Dump

Enter ADFU (off, hold Power, plug USB), start adfus, then use `nand.py`:

```sh
PY="env DYLD_LIBRARY_PATH=/opt/homebrew/lib .venv/bin/python"
mkdir -p dumps

$PY tools/adfu.py switch 0xbfc18000 build/adfus.bin
$PY tools/nand.py mbrec dumps/mbrec.bin
$PY tools/nand.py brec 0 dumps/brec0.bin
$PY tools/nand.py brec 1 dumps/brec1.bin
$PY tools/nand.py scan              # lists the LFI blocks, no dump
$PY tools/nand.py lfi 0 dumps/lfi_raw.bin
```

What each step does:

- `mbrec`: boot record 0. `nand.py` also prints the brec page size and pages
  per block from it; this runs at the start of every command.
- `brec N`: the two copies of the second-stage boot record. Prints the
  firmware size and checks the checksum. On my unit brec0 == brec1.
- `scan`: walks the blocks looking for LFI tags and prints the chain.
- `lfi N`: same scan, then dumps the whole chain raw. Takes a while (20 blocks
  of 256 x 8 KiB pages here). At the end it prints the `fwhelper` command line
  with the right numbers.
- `raw ROW COUNT OUT [PSIZE]`: raw pages, for poking around.

If a command times out, adfus probably died (see [adfu.md](adfu.md)):
power-cycle, re-enter ADFU, switch again, carry on from the step that failed.

## Repair and unpack

The raw dump holds both copies of the firmware back to back. `lfi_repair`
checks the header and each file's checksum and patches bad pages in the first
copy from the second (MLC NAND, a few flipped bits are normal). Then
`unpack_lfi` splits out the files into the current directory.

Use the numbers `nand.py lfi` printed, e.g. for my unit (firmware 0x13C4600
bytes = 0x9e23 sectors, 256 pages/block, 8 KiB pages):

```sh
F=vendor/actions_flash/fwhelper/fwhelper
$F dumps/lfi_raw.bin lfi_repair 0x9e23 0x100 0x2000 dumps/lfi.bin
mkdir -p fw/files && cd fw/files
../../$F ../../dumps/lfi.bin unpack_lfi
```

Check `scan_lfi` first if you want to see what's inside without extracting:
`$F dumps/lfi.bin scan_lfi`.

You should end up with ~120 files (`KERNEL.DRV`, `DRV_LCD.DRV`, `KEY.DRV`,
`*.AP`, `*.AL`, `*.STY`, `CONFIG.TXT`). `DRV_LCD.DRV` and `KEY.DRV` are where
the LCD init table and the key wiring in `payload/hw.h` came from.

Keep a copy of `dumps/` somewhere off this machine.
