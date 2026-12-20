"""Load a payload into RAM and run it.

  run.py [--boot] build/NAME.bin [timeout_s]

--boot : the player is fresh in boot-ROM ADFU mode (just plugged with Power held):
         load adfus first, in the SAME USB session (a second process right after the
         switch desyncs USB and adfus drops off the bus).
"""
import os, sys, time
sys.path.insert(0, 'tools')
import adfu

args = sys.argv[1:]
boot = "--boot" in args
args = [x for x in args if x != "--boot"]
blob = open(args[0], 'rb').read()
addr_file = os.path.splitext(args[0])[0] + '.addr'
load = int(open(addr_file).read(), 0) if os.path.exists(addr_file) else 0xbfc1e000
tmo = int(float(args[1]) * 1000) if len(args) > 1 else 300000

a = adfu.Adfu()
if boot:
    srv = open('build/adfus.bin', 'rb').read()
    a.writeram(0xbfc18000, srv)
    assert a.readram(0xbfc18000, len(srv)) == srv, "verification adfus"
    st = a.switch(0xbfc18000)
    print(f"adfus charge, switch status {st}")
    if st != 0:
        sys.exit(1)
    # talking to adfus on the same handle loses sync; a fresh handle works
    a.close()
    time.sleep(1)
    a = adfu.Adfu()

def load_blob(a):
    a.writeram(load, blob)
    assert a.readram(load, len(blob)) == blob, "verification RAM"

try:
    load_blob(a)
except Exception as e:
    # adfus sometimes re-enumerates after the switch: reopen and retry once
    print(f"echec apres switch ({e}), reouverture...")
    for _ in range(20):
        time.sleep(0.5)
        try:
            a = adfu.Adfu()
            break
        except Exception:
            pass
    else:
        sys.exit("plus d'appareil: adfus est tombe, refaire l'entree en ADFU")
    load_blob(a)
print(f"{len(blob)} octets charges, execution...")
t0 = time.time()
st, data = a.exec_ret(load, timeout=tmo)
print(f"status {st} apres {time.time() - t0:.1f} s, retour {data[:64]!r}")
