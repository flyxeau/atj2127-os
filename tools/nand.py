#!/usr/bin/env python3
"""READ-ONLY NAND access on ATJ2127 through adfus + nandread.bin (actions_flash payload).

Port of the read side of ilyakurdyukov/actions_flash actions_dump.c
(nandread_init / dump_brec / find_lfi / dump_nand). nandread only issues NAND
read / reset / set-features commands; nothing here can program or erase flash.

Requires adfus already running (adfu.py switch 0xbfc18000 build/adfus.bin).

  nand.py mbrec OUT                       read mbrec (boot record 0)
  nand.py brec IDX OUT                    dump brec copy IDX (0/1), print firmware size
  nand.py scan                            find_lfi scan only (list LFI block tags)
  nand.py lfi IDX OUT                     find_lfi and dump raw LFI chain
  nand.py raw ROW COUNT OUT [PSIZE]       raw pages
"""
import struct, sys, time
sys.path.insert(0, __import__("os").path.dirname(__file__))
import adfu

CODE = 0xBFC1E000
BUF = 0xBFC1A000
ARGS = 0x9FC1FFF0
NAND_ARGS = 0xBFC341E0
NANDREAD = __import__("os").path.join(__import__("os").path.dirname(__file__), "..", "build", "nandread.bin")

u16 = lambda b, o: struct.unpack_from("<H", b, o)[0]
u32 = lambda b, o: struct.unpack_from("<I", b, o)[0]


def checksum(mem, n):
    s = sum(struct.unpack_from(f"<{n // 2 - 1}H", mem, 2)) & 0xFFFF
    return u16(mem, 0) ^ ((s + 0x1234) & 0xFFFF)


class Nand:
    def __init__(self):
        self.a = adfu.Adfu()
        a = self.a
        blob = open(NANDREAD, "rb").read()
        a.writeram(CODE, blob)
        if a.readram(CODE, len(blob)) != blob:
            sys.exit("verification nandread echouee")
        a.writeram(ARGS, struct.pack("<II", 3, BUF))
        self.exec()
        res = u32(a.readram(ARGS - 8, 4), 0)
        if res != 0x12345678:
            sys.exit(f"lecture mbrec echouee (0x{res:08x})")
        self.mem = a.readram(BUF, 0x400)
        if self.mem[2] == 0xA5:
            self.mbrec_len = 0x200
        elif self.mem[2] == 0x5A:
            self.mbrec_len = 0x400
        else:
            sys.exit(f"mbrec invalide (octet 2 = {self.mem[2]:#x})")
        self.psize = u16(self.mem, 0xE)
        if self.psize & (self.psize - 1) or self.psize & ~0x7E00:
            sys.exit(f"taille de page brec inattendue {self.psize:#x}")
        if u16(self.mem, 0xC) == 0:
            sys.exit("config nand invalide")
        print(f"mbrec OK ({self.mbrec_len:#x} octets), page brec = {self.psize:#x}, "
              f"pages/bloc = {u16(self.mem, 0xC):#x}")

    def exec(self):
        st, _ = self.a.cmd([0xCD] + list(struct.pack("<III", 0x21, 0, CODE)), timeout=20000)
        if st != 0:
            sys.exit(f"exec status {st}")

    def set_psize(self, psize):
        if psize == self.psize:
            return
        self.psize = psize
        conf = bytearray(self.a.readram(NAND_ARGS + 0x14, 12))
        conf[0] = psize >> 9
        struct.pack_into("<H", conf, 10, psize)
        self.a.writeram(NAND_ARGS + 0x14, bytes(conf))

    def set_readmsk(self, n):
        self.a.writeram(NAND_ARGS + 8, struct.pack("<I", (2 << (n - 1)) - 1))

    def read(self, row, size):
        self.a.writeram(NAND_ARGS, struct.pack("<I", row))
        self.exec()
        return self.a.readram(BUF, size, step=0x2000) if size else b""

    def tags(self):
        return self.a.readram(NAND_ARGS + 12, 8)

    def end(self):
        self.a.writeram(ARGS, struct.pack("<I", 0x80))
        self.exec()

    def brec(self, idx, out=None):
        mem, psize = self.mem, self.psize
        if mem[2] != 0x5A:
            sys.exit("taille mbrec non supportee")
        n = 0x10000 // psize
        n2 = u16(mem, 0xC)
        if n2 == 0xC0:
            n2 = 0x100
        addr = mem[3 + idx] * n2
        data = bytearray()
        fw_size = 0
        last, i, count = psize, 0, n
        while i < count:
            k = last if i + 1 == count else psize
            data += self.read(addr, k)
            if i + 1 == n:
                head = bytes(data[:0x10000])
                brec_sec, brec2_sec = u16(head, 4), u16(head, 6)
                k2 = min(brec_sec << 9, 0x10000)
                if checksum(head, k2):
                    print("!! checksum brec incorrect")
                    break
                fw_size = u32(head, 8)
                print(f"brec{idx}: {brec_sec} / {brec2_sec} secteurs, firmware = {fw_size << 9:#x} octets")
                if out is None:
                    break
                k3 = brec2_sec << 9
                last = ((k3 - 1) & (psize - 1)) + 1
                count = (k3 + psize - 1) // psize
            if not mem[0x3C0]:
                addr += 1
            else:
                addr += mem[0x3C5 + i] - mem[0x3C4 + i]
            i += 1
        self.brec_head = bytes(data[:0x400])
        if out:
            open(out, "wb").write(data)
            print(f"{len(data)} octets -> {out}")
        return fw_size

    def find_lfi(self, idx, out=None):
        fw_size = self.brec(idx)
        if not fw_size:
            sys.exit("taille firmware inconnue")
        mem = self.mem
        lpsize = self.brec_head[0x89] << 9
        print(f"page LFI = {lpsize:#x}")
        self.set_psize(lpsize)
        npages = u16(mem, 0xC)
        npages2 = 0x100 if npages == 0xC0 else npages
        nblock = u16(self.brec_head, 0x8E)
        print(f"blocs a scanner = {nblock}")
        n = 1
        if mem[9] <= 0xC:
            n <<= 1
        if mem[9] >= 0x18:
            n <<= 1
        self.set_readmsk(n)
        tab = {}
        dup = False
        t0 = time.time()
        for i in range(nblock):
            self.read(i * npages2, 0)
            b = self.tags()
            if b[0] != 0xFF or b[1] != 0x40:
                continue
            print(f"  {i * npages2:#x}: {b.hex(' ')}")
            if b[3] or u32(b, 4):
                continue
            if b[2] in tab:
                dup = True
            tab[b[2]] = i
        print(f"scan termine en {time.time() - t0:.1f} s")
        if dup:
            sys.exit("!!! tags dupliques")
        if not tab:
            sys.exit("!!! aucun noeud LFI")
        k = max(tab) + 1
        if len(tab) != k:
            sys.exit("!!! chaine LFI avec trous")
        print(f"chaine LFI : {k} blocs {[hex(tab[j] * npages2) for j in range(k)]}")
        if not out:
            return
        self.set_readmsk(lpsize >> 9)
        with open(out, "wb") as fo:
            for j in range(k):
                addr = tab[j] * npages2
                for p in range(npages):
                    fo.write(self.read(addr + p, lpsize))
        print(f"LFI brut -> {out}\n fwhelper: lfi_repair {fw_size:#x} {npages:#x} {lpsize:#x}")


def main():
    cmd = sys.argv[1]
    x = Nand()
    try:
        if cmd == "mbrec":
            open(sys.argv[2], "wb").write(x.mem[:x.mbrec_len])
            print(f"mbrec -> {sys.argv[2]}")
        elif cmd == "brec":
            x.brec(int(sys.argv[2]), sys.argv[3])
        elif cmd == "scan":
            x.find_lfi(int(sys.argv[2]) if len(sys.argv) > 2 else 0)
        elif cmd == "lfi":
            x.find_lfi(int(sys.argv[2]), sys.argv[3])
        elif cmd == "raw":
            row, count, out = int(sys.argv[2], 0), int(sys.argv[3], 0), sys.argv[4]
            ps = int(sys.argv[5], 0) if len(sys.argv) > 5 else x.psize
            if ps != x.psize:
                x.set_psize(ps)
                x.set_readmsk(ps >> 9)
            with open(out, "wb") as fo:
                for i in range(count):
                    fo.write(x.read(row + i, ps))
            print(f"{count} pages -> {out}")
    finally:
        x.end()


if __name__ == "__main__":
    main()
