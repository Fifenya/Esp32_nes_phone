"""Корпуса (STL): передняя и задняя половины и колпачки кнопок. z=0 — низ платы, Y вверх."""
import os, sys
import numpy as np
import trimesh
from manifold3d import Manifold, CrossSection
from design import VARIANTS, build

PCB = 1.6
GAP, WALL, PLATE = 0.5, 2.0, 2.0       # зазор вокруг платы, стенка, крышки
FRONT_IN = 17.0                        # от верха платы до внутренней стороны лицевой панели
BACK_IN = {'socket': 17.0, 'module': 12.0}   # от низа платы до дна
WINDOW = (62.0, 45.0)                  # окно экрана; СВЕРИТЬ со своим модулем
SW_H = {'SW6': 5.0, 'SW12': 7.3}       # высота тактовой кнопки от платы
CAP = {'UP': 7, 'DOWN': 7, 'LEFT': 7, 'RIGHT': 7, 'A': 11, 'B': 11, 'SELECT': 6, 'START': 6, 'MENU': 6, 'RESET': 4}
PROUD = 1.8                            # насколько колпачок выступает над панелью

def box(x0, y0, z0, x1, y1, z1):
    return Manifold.cube((x1 - x0, y1 - y0, z1 - z0)).translate((x0, y0, z0))

def cyl(x, y, z0, z1, d):
    return Manifold.cylinder(z1 - z0, d / 2, d / 2, 64).translate((x, y, z0))

def rbox(x0, y0, z0, x1, y1, z1, r):
    cs = CrossSection.square((x1 - x0 - 2 * r, y1 - y0 - 2 * r)).translate((x0 + r, y0 + r))
    cs = cs.offset(r, quality=64)
    return Manifold.extrude(cs, z1 - z0).translate((0, 0, z0))

def centre(part):
    xs = [p['x'] for p in part['pads']]; ys = [p['y'] for p in part['pads']]
    return (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2

def shells(variant):
    mount, form, lr = variant
    b = build(*variant)
    W, H = b.w, b.h
    Y = lambda y: H - y
    by_ref = {p['ref']: p for p in b.parts}
    o = GAP + WALL
    zb, zf = -BACK_IN[mount] - PLATE, PCB + FRONT_IN + PLATE
    front = rbox(-o, -o, PCB, W + o, H + o, zf, 6) - rbox(-GAP, -GAP, PCB, W + GAP, H + GAP, zf - PLATE, 1)
    back = rbox(-o, -o, zb, W + o, H + o, PCB, 6) - rbox(-GAP, -GAP, zb + PLATE, W + GAP, H + GAP, PCB, 1)
    # стойки под винты M2.5 (саморезы 20-30 мм со стороны дна)
    for hx in (3.5, W - 3.5):
        for hy in (3.5, H - 3.5):
            front += cyl(hx, Y(hy), PCB, zf - PLATE + 0.01, 6) - cyl(hx, Y(hy), PCB, zf - PLATE, 2.1)
            back += cyl(hx, Y(hy), zb + PLATE - 0.01, 0, 6)
            back -= cyl(hx, Y(hy), zb, 0, 2.8) + cyl(hx, Y(hy), zb, zb + 3, 5.4)
    # окно экрана по центру модуля 86x50
    cx, cy = W / 2, Y(4 + (10 if lr else 0) + 25)
    front -= box(cx - WINDOW[0] / 2, cy - WINDOW[1] / 2, zf - PLATE - 1, cx + WINDOW[0] / 2, cy + WINDOW[1] / 2, zf + 1)
    caps = []
    for p in b.parts:
        if p['fp'] not in SW_H or p['side'] != 'F':
            continue
        label = p['value']
        d = CAP[label]
        x, y = centre(p); y = Y(y)
        front -= cyl(x, y, zf - PLATE - 1, zf + 1, d + 0.6)
        z0 = PCB + SW_H[p['fp']]                       # верх толкателя кнопки
        inner = zf - PLATE
        stem = cyl(x, y, z0, inner - 1.2 + 0.01, min(d, 5))
        flange = cyl(x, y, inner - 1.2, inner, d + 2.2)
        head = cyl(x, y, inner - 0.01, zf + PROUD, d)
        caps.append((label, stem + flange + head))
    if lr:
        for ref in ('SW11', 'SW12'):
            p = by_ref[ref]
            x = p['x'] + 2.25                           # ось толкателя углового микрика
            tip = H - (p['y'] - 3.85)                   # конец толкателя (Y вверх)
            z = PCB + 3.5
            inner, outer = H + GAP, H + o
            front -= box(x - 9, inner - 0.01, z - 3.6, x + 9, inner + 1.2, z + 3.6)   # карман под бортик
            front -= box(x - 7.3, inner, z - 2.8, x + 7.3, outer + 1, z + 2.8)        # отверстие
            flange = box(x - 8.6, inner, z - 3.3, x + 8.6, inner + 1.0, z + 3.3)
            head = rbox(x - 7, inner + 0.99, z - 2.5, x + 7, outer + 3, z + 2.5, 1.5)
            nub = box(x - 1.5, tip, z - 1.2, x + 1.5, inner + 0.01, z + 1.2)
            caps.append((ref, flange + head + nub))
    # вырезы в нижней стенке: USB-C и выключатель
    ux, _ = centre(by_ref['J2'])
    back -= box(ux - 5.5, -o - 1, -4.6, ux + 5.5, 0.5, 1.0)
    sw = by_ref['SW13']
    back -= box(sw['x'] - 6, -o - 1, -4.6, sw['x'] + 2, 0.5, -0.2)
    # отверстия динамика на дне (ряды щелей)
    sx = cx + (34 if form == 'h' else 0)
    sy = Y(H - 40 if form == 'h' else H - 30)
    for i in range(-3, 4):
        back -= box(sx + i * 3.5 - 0.8, sy - 9, zb - 1, sx + i * 3.5 + 0.8, sy + 9, zb + PLATE + 0.1)
    if mount == 'module':                               # отверстие под кнопку BOOT (скрепкой)
        x, y = centre(by_ref['SW14'])
        back -= cyl(x, Y(y), zb - 1, zb + PLATE + 0.1, 2.5)
    return b, front, back, caps

def save(m, path):
    mesh = m.to_mesh()
    t = trimesh.Trimesh(vertices=np.array(mesh.vert_properties)[:, :3], faces=np.array(mesh.tri_verts))
    t.export(path)
    return t

def solids(b, lr):
    """Упрощённые объёмы платы, деталей и экрана - для проверки пересечений с корпусом."""
    H = b.h
    out = [('плата', box(0, 0, 0, b.w, H, PCB) - sum((cyl(x, H - y, -1, 3, d) for x, y, d in b.holes), Manifold()))]
    front_h = {'SW6': 3.5, 'SW12': 3.8, 'SWRA': 7.0}
    back_h = {'WROOM': 3.3, 'USB': 3.3, 'JST': 8.0, 'SLIDE': 4.5, 'DEVKIT': 15.8, 'CHG': 1.8, 'SMA': 2.5, 'HDR4': 8.5, 'HDR2': 8.5, 'SW6': 5.0}
    for p in b.parts:
        x0, y0, x1, y1 = p['box']
        if p['fp'] == 'SLIDE':
            y1 = min(y1, p['y'] + 2.2)                  # рычажок проверяется вырезом
        if p['side'] == 'F' and p['fp'] in front_h:
            if p['fp'] == 'SWRA':
                out.append((p['ref'], box(p['x'] - 1.5, H - p['y'] - 4.2, PCB, p['x'] + 6, H - p['y'] + 2.59, PCB + 7)))
            else:
                x = (min(q['x'] for q in p['pads']) + max(q['x'] for q in p['pads'])) / 2
                y = (min(q['y'] for q in p['pads']) + max(q['y'] for q in p['pads'])) / 2
                s = 3 if p['fp'] == 'SW6' else 6
                out.append((p['ref'], box(x - s, H - y - s, PCB, x + s, H - y + s, PCB + front_h[p['fp']])))
        elif p['side'] == 'B':
            h = back_h.get(p['fp'], 1.5)
            out.append((p['ref'], box(x0, H - y1, -h, x1, H - y0, 0)))
    my = 4 + (10 if lr else 0)
    mx = (b.w - 86) / 2
    out.append(('модуль дисплея', box(mx, H - my - 50, PCB + 11, mx + 86, H - my, PCB + 12.6)))
    out.append(('стекло дисплея', box(mx + 8, H - my - 50, PCB + 12.6, mx + 78, H - my, PCB + 16.4)))
    return out

if __name__ == '__main__':
    root = os.path.join(os.path.dirname(__file__), '..', 'enclosure')
    for v in VARIANTS:
        b, front, back, caps = shells(v)
        d = f'{root}/{b.name}'
        os.makedirs(d, exist_ok=True)
        problems = []
        whole = [('перед', front), ('зад', back)] + caps
        for cname, c in whole:
            for sname, s in solids(b, v[2]):
                vol = (c ^ s).volume()
                if vol > 0.5:
                    problems.append((cname, sname, round(vol, 1)))
        for i, (n1, c1) in enumerate(whole):
            for n2, c2 in whole[i + 1:]:
                if (c1 ^ c2).volume() > 0.5:
                    problems.append((n1, n2, round((c1 ^ c2).volume(), 1)))
        a = save(front, f'{d}/front.stl'); c = save(back, f'{d}/back.stl')
        # колпачки - в один файл, в ряд, лежат на z=0
        row, x = Manifold(), 0
        for name, m in caps:
            if name in ('SW11', 'SW12'):
                m = m.rotate((90, 0, 0))
            x0, y0, z0, x1, y1, z1 = m.bounding_box()
            row += m.translate((x - x0, -y0, -z0)); x += x1 - x0 + 3
        save(row, f'{d}/buttons.stl')
        pieces = [len(front.decompose()), len(back.decompose())]
        print(b.name, 'watertight', a.is_watertight, c.is_watertight, 'тел', pieces, 'пересечения', problems[:8],
              'габарит', [round(float(q), 1) for q in (a.extents[0], a.extents[1], a.bounds[1][2] - c.bounds[0][2])])
