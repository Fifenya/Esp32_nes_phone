"""Независимая проверка результата разводки геометрией shapely: зазоры, связность, края, отверстия."""
from shapely.geometry import box, Point, LineString
from shapely.strtree import STRtree
from route import width

def shapes(b, tracks, vias):
    out = []   # (слой, цепь, геометрия, метка)
    for p in b.pads:
        x, y, w, h = p['x'], p['y'], p['w'], p['h']
        if p['shape'] == 'circle':
            g = Point(x, y).buffer(w / 2, 32)
        elif p['shape'] == 'oval' and abs(w - h) > 0.01:
            r = min(w, h) / 2
            d = (max(w, h) / 2 - r)
            g = LineString([(x - d, y), (x + d, y)] if w > h else [(x, y - d), (x, y + d)]).buffer(r, 16)
        elif p['shape'] == 'oval':
            g = Point(x, y).buffer(w / 2, 32)
        else:
            g = box(x - w / 2, y - h / 2, x + w / 2, y + h / 2)
        net = p['net'] or f"nc:{p['ref']}:{id(p)}"
        for l in ('F', 'B'):
            if p['layer'] in (l, '*'):
                out.append((l, net, g, ('pad', p['ref'], p['num'], id(p))))
    for i, (net, l, pts) in enumerate(tracks):
        out.append((l, net, LineString(pts).buffer(width(net) / 2, 16), ('track', i)))
    for i, (net, x, y) in enumerate(vias):
        for l in ('F', 'B'):
            out.append((l, net, Point(x, y).buffer(0.3, 32), ('via', i)))
    return out

def check(b, tracks, vias, clearance=0.149):
    errors = []
    sh = shapes(b, tracks, vias)
    for layer in ('F', 'B'):
        items = [s for s in sh if s[0] == layer]
        tree = STRtree([s[2] for s in items])
        for i, a in enumerate(items):
            for j in tree.query(a[2].buffer(clearance)):
                c = items[j]
                if j <= i or a[1] == c[1] or (a[3][0] == 'pad' and c[3][0] == 'pad' and a[3][1] == c[3][1]):
                    continue
                d = a[2].distance(c[2])
                if d < clearance:
                    errors.append(f'зазор {d:.3f} {layer} {a[1]} {a[3][:3]} / {c[1]} {c[3][:3]}')
    # связность: объединение касающихся фигур одной цепи
    parent = list(range(len(sh)))
    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]; x = parent[x]
        return x
    def union(x, y): parent[find(x)] = find(y)
    tree = STRtree([s[2] for s in sh])
    same_item = {}
    for i, a in enumerate(sh):
        same_item.setdefault(a[3], []).append(i)
        for j in tree.query(a[2]):
            c = sh[j]
            if j > i and a[1] == c[1] and a[0] == c[0] and a[2].intersects(c[2]):
                union(i, j)
    for ids in same_item.values():
        for k in ids[1:]:
            union(ids[0], k)
    groups = {}
    for i, a in enumerate(sh):
        if a[3][0] == 'pad':
            groups.setdefault(a[1], set()).add(find(i))
    for net, g in groups.items():
        if len(g) > 1:
            errors.append(f'разрыв цепи {net}: {len(g)} частей')
    for l, net, g, tag in sh:
        x0, y0, x1, y1 = g.bounds
        if tag[0] != 'pad' and (x0 < 0.29 or y0 < 0.29 or x1 > b.w - 0.29 or y1 > b.h - 0.29):
            errors.append(f'медь у края {net} {tag}')
        if tag[0] != 'pad':
            for k in b.keepouts:
                if g.intersects(box(*k)):
                    errors.append(f'в зоне антенны {net} {tag}')
        for hx, hy, d in b.holes:
            if g.distance(Point(hx, hy)) < d / 2 + 0.15:
                errors.append(f'у отверстия {net} {tag} ({hx},{hy})')
    return errors
