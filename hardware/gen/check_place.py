from design import *
def box(p): return (p['x']-p['w']/2, p['y']-p['h']/2, p['x']+p['w']/2, p['y']+p['h']/2)
def bad(b):
    out = set()
    for i, p in enumerate(b.pads):
        x0,y0,x1,y1 = box(p)
        if x0 < 0.3 or y0 < 0.3 or x1 > b.w-0.3 or y1 > b.h-0.3: out.add(('край', p['ref'], p['num'], round(x0,1), round(y0,1), round(x1,1), round(y1,1)))
        for q in b.pads[i+1:]:
            if p['ref']==q['ref'] or not (p['layer']==q['layer'] or '*' in (p['layer'],q['layer'])): continue
            a0,b0,a1,b1 = box(q)
            if x0-0.3 < a1 and a0-0.3 < x1 and y0-0.3 < b1 and b0-0.3 < y1: out.add(('пересечение', p['ref'], q['ref']))
        for hx,hy,d in b.holes:
            if x0-0.3 < hx+d/2 and hx-d/2 < x1+0.3 and y0-0.3 < hy+d/2 and hy-d/2 < y1+0.3: out.add(('отверстие', p['ref'], round(hx), round(hy)))
    ps = [p for p in b.parts if 'box' in p]
    for i,p in enumerate(ps):
        a=p['box']
        for q in ps[i+1:]:
            c=q['box']
            if p['side']==q['side'] and 'DEVKIT' not in (p['fp'],q['fp']) and a[0]<c[2] and c[0]<a[2] and a[1]<c[3] and c[1]<a[3]: out.add(('корпуса',p['ref'],p['fp'],q['ref'],q['fp']))
    return out
for v in VARIANTS:
    b = build(*v); o = bad(b)
    print(b.name, len(b.parts), len(b.pads), len(o), sorted(o, key=str)[:14])
