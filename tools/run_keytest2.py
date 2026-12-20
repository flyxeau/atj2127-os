import struct, sys, time
sys.path.insert(0, 'tools')
import adfu
a = adfu.Adfu()
blob = open('build/keytest2.bin', 'rb').read()
a.writeram(0xbfc1e000, blob)
assert a.readram(0xbfc1e000, len(blob)) == blob
t0 = time.time()
st, data = a.exec_ret(0xbfc1e000, timeout=240000)
r = struct.unpack('<22I', data)
print(f"status {st}, duree {time.time() - t0:.1f} s, echantillons {r[21]}, power {r[20]}")
for name, an, orr in (("A", r[0], r[1]), ("B", r[2], r[3])):
    ch = an ^ orr
    print(f"GPIO_{name}: and={an:08x} or={orr:08x} bits qui ont change: {[i for i in range(32) if ch >> i & 1]}")
for i in range(8):
    lo, hi = r[4 + i], r[12 + i]
    print(f"PMU+0x{0x30 + 4 * i:02x}: min={lo:08x} max={hi:08x}{'  <-- varie' if lo != hi else ''}")
