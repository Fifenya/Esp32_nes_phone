import subprocess, sys, json
from design import *
STEP, CLR = 0.1, 0.16
POWER = {'VBUS', 'SYS', 'BAT', '3V3', '3V3_REG'}
def width(net): return 0.4 if net in POWER else 0.3 if net in ('GND', 'SPK_P', 'SPK_N') else 0.25

def route(variant):
    b = build(*variant)
    names = sorted({p['net'] for p in b.pads if p['net']})
    idx = {n: i for i, n in enumerate(names)}
    inp = [f'{b.w} {b.h} {STEP} {CLR} {len(names)}'] + [f'{n} {width(n)/2}' for n in names]
    lay = {'F': 0, 'B': 1, '*': 2}
    for p in b.pads:
        inp.append(f"P {idx.get(p['net'], -1)} {lay[p['layer']]} {p['x']} {p['y']} {p['w']} {p['h']}")
    inp += [f'H {x} {y} {d}' for x, y, d in b.holes]
    inp += ['K %f %f %f %f' % k for k in b.keepouts]
    inp.append('END')
    r = subprocess.run(['./router'], input='\n'.join(inp), capture_output=True, text=True)
    tracks, vias = [], []
    for line in r.stdout.split('\n'):
        f = line.split()
        if not f: continue
        if f[0] == 'T':
            v = list(map(float, f[3:]))
            tracks.append((names[int(f[1])], 'F' if f[2] == '0' else 'B', list(zip(v[::2], v[1::2]))))
        else:
            vias.append((names[int(f[1])], float(f[2]), float(f[3])))
    log = r.stderr.strip().split('\n')
    return b, tracks, vias, r.returncode, log

if __name__ == '__main__':
    import time
    v = VARIANTS[int(sys.argv[1])]
    t = time.time()
    b, tr, vi, code, log = route(v)
    print(b.name, 'code', code, 'tracks', len(tr), 'vias', len(vi), round(time.time() - t, 1), 's')
    print('\n'.join(l for l in log if l[:4] in ('FAIL','RESU')))
