import struct, sys, time
sys.path.insert(0, 'tools')
import adfu
a = adfu.Adfu()
blob = open('build/keytest.bin', 'rb').read()
a.writeram(0xbfc1e000, blob)
assert a.readram(0xbfc1e000, len(blob)) == blob
t0 = time.time()
st, data = a.exec_ret(0xbfc1e000, timeout=240000)
print(f"status {st}, duree {time.time() - t0:.1f} s")
h = struct.unpack('<66I', data)
print("echantillons", h[65], "power appuye", h[64])
for v in range(64):
    if h[v]:
        print(f"  ADC 0x{v:02x}: {h[v]}")
