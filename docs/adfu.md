# ADFU on the ATJ2127

ADFU is the boot ROM's USB recovery mode (player off, hold Power, plug USB).
It shows up as `10d6:10d6`, vendor class ff/ff/ff, bulk OUT `0x02`, bulk IN
`0x81`.

Notes collected from [actions_flash](https://github.com/ilyakurdyukov/actions_flash),
[yoton-rockbox](https://github.com/timschmidt/yoton-rockbox) and a lot of
power-cycling. `tools/adfu.py` implements all of this.

## Framing

Mass-storage style CBW/CSW over the bulk pipes:

- CBW: `USBC`, tag 0, transfer length, flags (0x80 = data in), LUN 0, CDB
  length 16, CDB
- optional data phase
- CSW: 13 bytes, `USBS`, status in byte 12 (0 = OK)

Most commands use a `cd` CDB:

```
cd | subcmd (LE32) | length (LE32) | address (LE32)
```

| subcmd | name | dir | notes |
|---|---|---|---|
| 0x13 | WRITERAM | out | `adfu.py` sends 512 B chunks |
| 0x93 | READRAM | in | |
| 0x20 | SWITCH | - | jump to code at address, used to start `adfus` |
| 0x21 | EXEC | - | call code at address, returns when it returns |
| 0x22 | RETSIZE | in, 4 B | size of the buffer the last EXEC returned |
| 0x23 | READRET | in | read that buffer |
| 0x10 / 0x60 | flash | | **not implemented here, on purpose** |

There's also `cc` (identify), which returns 0x12 bytes starting with
`\0CADFUD` and the chip id (0x10d6 here). **Boot ROM only**, see below.

A payload's entry point returns a pointer to `{ void *addr; unsigned size; }`;
RETSIZE / READRET fetch that buffer. That's how `os.c` and the probes send
results back.

## Boot sequence

The boot ROM does **not** support EXEC. It answers status 2 and the pipe then
hangs until a power-cycle. So:

1. WRITERAM `adfus.bin` to 0xbfc18000 (built from actions_flash's `adfus.c`)
2. READRAM it back and compare
3. SWITCH to 0xbfc18000
4. now talking to `adfus`: WRITERAM payload to 0xbfc1e000, EXEC, RETSIZE, READRET

`tools/run.py --boot` does exactly that, in one process.

## Gotchas

**adfus has no error handling.** Once it runs, any malformed or unknown CBW,
`cc` included, makes it drop off the bus and spin forever. Only fix: hold
Power 10-15 s until the player is off, then re-enter ADFU.

**Data toggle after SWITCH.** `adfus` re-initialises the USB core, which
resets the device's OUT endpoint data toggle to DATA0. The host doesn't know
and keeps its own. If the host has sent an odd number of OUT packets so far
(counting the SWITCH CBW itself), its next packet goes out as DATA1, the
device drops it as a duplicate, and adfus is now reading a shifted stream ->
see previous point. `adfu.py` counts OUT packets and, if needed, sends one
extra ROM identify before SWITCH to make the count even.

**Don't re-configure.** Calling SET_CONFIGURATION on an already configured
device resets the host-side toggles, adfus doesn't follow, same result.
`adfu.py` only configures when there's no active configuration. In practice
this means: don't start a second process right after a SWITCH, chain
everything in one session (`run.py --boot`, or `adfu.py switch ... sleep 1
exec ...`).

## Safety

`adfu.py` refuses any WRITERAM address outside
0xbfc18000-0xbfc40000 (or the 0x9fc mirror), and there's no flash command in
it at all. The worst a bad payload can do is hang the chip until you power it
off.

Rockbox's `utils/atj2137/adfuload` is for the ATJ213x (10d6:ff96, EP
0x01/0x82) and won't work here without changes.
