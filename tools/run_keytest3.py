import struct, sys, time
sys.path.insert(0, 'tools')
import adfu
a = adfu.Adfu()
blob = open('build/keytest3.bin', 'rb').read()
a.writeram(0xbfc1e000, blob)
assert a.readram(0xbfc1e000, len(blob)) == blob
st, data = a.exec_ret(0xbfc1e000, timeout=240000)
r = struct.unpack(f'<{len(data) // 4}I', data)
n, s0 = r[0], r[1]
fmt = lambda s: f"A1={s & 1} A31={s >> 1 & 1} B21={s >> 2 & 1} PWR={s >> 3 & 1} MTX={s >> 4 & 1}"
print(f"status {st}; repos: {fmt(s0)}; {n} changements")
for e in r[2:2 + n]:
    t, s = e >> 8, e & 0xff
    diff = s ^ s0
    print(f"  t={t * 15 / 1000:5.1f}s  {fmt(s)}   actifs: {[x for i, x in enumerate(['A1','A31','B21','PWR','MTX']) if diff >> i & 1]}")
