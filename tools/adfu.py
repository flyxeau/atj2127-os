#!/usr/bin/env python3
"""Minimal ADFU client (RAM only, no flash write) for Actions players in boot-ROM mode (10d6:10d6).

  adfu.py info                       chip identify (cc)
  adfu.py read ADDR SIZE OUT         boot-ROM READRAM (cd 93), read-only
  adfu.py switch ADDR FILE           load FILE to RAM and switch to it (adfus server)
  adfu.py exec ADDR FILE             load FILE to RAM, exec, print returned buffer

RAM only: addresses outside 0xbfc18000-0xbfc40000 (and the 0x9fc mirror) are refused.
There is deliberately no flash write command (cd 10 / cd 60) here.

Protocol notes from timschmidt/yoton-rockbox FINDINGS.md (ATJ2157) and
ilyakurdyukov/actions_flash.
"""
import struct, sys
import usb.core, usb.util

CHIP_IDS = {0x10D6: "ATJ2127 (MIPS)", 0x3051: "ATJ2157 (ARM Cortex-M4)"}


class Adfu:
    def __init__(self):
        d = usb.core.find(idVendor=0x10D6, idProduct=0x10D6)
        if d is None:
            sys.exit("pas d'appareil en mode ADFU (10d6:10d6)")
        # Never re-send SET_CONFIGURATION to a configured device: it resets the
        # host data toggles, adfus does not, and the next CBW is lost -> adfus hangs.
        try:
            cfg = d.get_active_configuration()
        except usb.core.USBError:
            cfg = None
        if cfg is None:
            d.set_configuration()
        usb.util.claim_interface(d, 0)
        self.d = d
        self.ep_out, self.ep_in = 0x02, 0x81
        # OUT packets sent in this session (data toggle parity, see switch()).
        self.out_pkts = 0

    def _out(self, data, timeout):
        self.d.write(self.ep_out, data, timeout)
        self.out_pkts += max(1, (len(data) + 511) // 512)

    def cmd(self, cdb, data_in=0, timeout=5000):
        cdb = bytes(cdb).ljust(16, b"\0")
        flags = 0x80 if data_in else 0
        cbw = struct.pack("<IIIBBB", 0x43425355, 0, data_in, flags, 0, 16) + cdb
        self._out(cbw, timeout)
        buf = b""
        if data_in:
            buf = bytes(self.d.read(self.ep_in, data_in + 13, timeout))
            if len(buf) == data_in:
                buf += bytes(self.d.read(self.ep_in, 13, timeout))
            data, csw = buf[:-13], buf[-13:]
        else:
            data, csw = b"", bytes(self.d.read(self.ep_in, 13, timeout))
        status = csw[12] if len(csw) == 13 and csw[:4] == b"USBS" else -1
        return status, data

    def info(self):
        st, data = self.cmd([0xCC, 0, 0, 0, 0, 0, 0, 0x12], data_in=0x12)
        return st, data

    @staticmethod
    def _check_ram(addr, n):
        a = addr & ~1
        lo, hi = 0x18000, 0x40000
        if (a & 0xDFFC0000) != 0x9FC00000 or not (lo <= (a & 0x3FFFF) and (a & 0x3FFFF) + n <= hi):
            raise SystemExit(f"adresse refusee {addr:#x} (+{n:#x}) : hors RAM payload")

    def writeram(self, addr, data, step=0x200):
        self._check_ram(addr, len(data))
        for i in range(0, len(data), step):
            c = data[i:i + step]
            cdb = [0xCD] + list(struct.pack("<III", 0x13, len(c), addr + i))
            cbw = struct.pack("<IIIBBB", 0x43425355, 0, len(c), 0, 0, 16) + bytes(cdb).ljust(16, b"\0")
            self._out(cbw, 5000)
            self._out(c, 5000)
            csw = bytes(self.d.read(self.ep_in, 13, 5000))
            if csw[:4] != b"USBS" or csw[12] != 0:
                raise RuntimeError(f"WRITERAM @ {addr + i:#x}: {csw.hex()}")

    def switch(self, addr):
        """Boot ROM -> adfus. adfus re-inits the USB core, which resets the device's
        OUT data toggle to DATA0 while the host keeps its own. If the number of OUT
        packets sent before (including the switch CBW) is odd, the host's next packet
        is DATA1, the device drops it as a duplicate and adfus dies on the shifted
        stream. So pad with one ROM identify (1 OUT packet) to make the count even."""
        if (self.out_pkts + 1) % 2:
            self.info()
        return self.cmd([0xCD] + list(struct.pack("<III", 0x20, 0, addr)))[0]

    def close(self):
        import usb.util
        try:
            usb.util.release_interface(self.d, 0)
        except Exception:
            pass
        usb.util.dispose_resources(self.d)

    def exec_ret(self, addr, timeout=60000):
        st, _ = self.cmd([0xCD] + list(struct.pack("<III", 0x21, 0, addr)), timeout=timeout)
        if st != 0:
            return st, b""
        st, sz = self.cmd([0xCD] + list(struct.pack("<III", 0x22, 4, 0)), data_in=4)
        n = struct.unpack("<I", sz)[0]
        if n == 0 or n > 0x40000:
            return st, sz
        st, data = self.cmd([0xCD] + list(struct.pack("<III", 0x23, n, 0)), data_in=n)
        return st, data

    def readram(self, addr, n, step=0x200):
        out = b""
        while len(out) < n:
            c = min(step, n - len(out))
            cdb = [0xCD] + list(struct.pack("<III", 0x93, c, addr + len(out)))
            st, data = self.cmd(cdb, data_in=c)
            if st != 0:
                raise RuntimeError(f"READRAM @ {addr + len(out):#x}: status {st}")
            out += data
        return out


NARGS = {"info": 0, "read": 3, "switch": 2, "exec": 2, "sleep": 1}


def main():
    """Commands can be chained in one USB session:
    adfu.py switch 0xbfc18000 build/adfus.bin sleep 1 exec 0xbfc1e000 build/hello.bin"""
    args = sys.argv[1:]
    a = Adfu()
    while args:
        c = args.pop(0)
        if c not in NARGS:
            sys.exit(f"commande inconnue {c}")
        p, args = args[:NARGS[c]], args[NARGS[c]:]
        if c == "sleep":
            import time; time.sleep(float(p[0]))
        elif c == "info":
            st, data = a.info()
            print(f"status={st} raw={data.hex(' ')} ascii={data!r}")
            if data[1:7] == b"CADFUD":
                cid = data[7] << 8 | data[8]
                print(f"chip id 0x{cid:04x} -> {CHIP_IDS.get(cid, 'inconnu')}")
        elif c == "read":
            addr, size, out = int(p[0], 0), int(p[1], 0), p[2]
            data = a.readram(addr, size)
            open(out, "wb").write(data)
            print(f"{len(data)} octets lus depuis {addr:#x} -> {out}")
        else:
            addr, blob = int(p[0], 0), open(p[1], "rb").read()
            a.writeram(addr & ~1, blob)
            if a.readram(addr & ~1, len(blob)) != blob:
                sys.exit("verification de la RAM echouee, rien n'est execute")
            print(f"{len(blob)} octets charges a {addr & ~1:#x}, verifies")
            if c == "switch":
                st = a.switch(addr)
                print("switch status", st)
                if st != 0:
                    sys.exit("switch refuse")
            else:
                st, data = a.exec_ret(addr)
                print(f"exec status={st} retour={data!r}")


if __name__ == "__main__":
    main()
