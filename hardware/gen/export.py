"""Экспорт: EasyEDA Standard PCB (json), BOM, CPL, список цепей и картинки-превью."""
import csv, json, os, pickle
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.patches import Rectangle, Circle
from design import VARIANTS, build, footprint
from route import width
from strokefont import strokes

OUT = os.path.join(os.path.dirname(__file__), '..', 'boards')
OX, OY = 4000, 3000
def u(mm): return round(mm / 0.254, 4)
def X(mm): return round(OX + mm / 0.254, 4)
def Y(mm): return round(OY + mm / 0.254, 4)
def pts(p): return ' '.join(f'{X(a)} {Y(b)}' for a, b in p)

class Ids:
    n = 0
    def __call__(self):
        self.n += 1
        return f'gge{self.n}'

def silk_lines(b):
    """(слой F/B, ломаная, толщина) - контуры деталей, позиционные обозначения, подписи."""
    out = []
    for p in b.parts:
        if p['fp'] in ('R', 'C', 'C8', 'LED', 'SOT23', 'SOT235', 'SMA', 'AMP', 'CHG'):
            a = p['box']
            cx, cy = (a[0] + a[2]) / 2, (a[1] + a[3]) / 2
            continue   # мелким SMD только обозначения не печатаем - монтирует завод
        if 'box' not in p or p['fp'] in ('USB',):
            continue
        x0, y0, x1, y1 = p['box']
        x0, y0, x1, y1 = max(x0, 0.2), max(y0, 0.2), min(x1, b.w - 0.2), min(y1, b.h - 0.2)
        out.append((p['side'], [(x0, y0), (x1, y0), (x1, y1), (x0, y1), (x0, y0)], 0.15))
    for x, y, text, side, size in b.labels:
        for s in strokes(text, x, y - size / 2, size, mirror=side == 'B'):
            out.append((side, s, 0.15))
    # пометка вывода 1 у гнезда дисплея и плюса аккумулятора
    for p in b.parts:
        if p['ref'] in ('J1', 'J3'):
            q = p['pads'][0]
            for s in strokes('1' if p['ref'] == 'J1' else '+', q['x'] - 3.4, q['y'] - 0.7, 1.4, mirror=p['side'] == 'B'):
                out.append((p['side'], s, 0.2))
    # обрезаем подписи, наезжающие на площадки
    def clear(side, line):
        for q in b.pads:
            if q['layer'] not in (side, '*'):
                continue
            for i in range(len(line) - 1):
                (ax, ay), (bx, by) = line[i], line[i + 1]
                for k in range(21):
                    px, py = ax + (bx - ax) * k / 20, ay + (by - ay) * k / 20
                    if abs(px - q['x']) < q['w'] / 2 + 0.15 and abs(py - q['y']) < q['h'] / 2 + 0.15:
                        return False
        return True
    return [s for s in out if clear(s[0], s[1])]

def easyeda(b, tracks, vias):
    gid = Ids()
    shapes = []
    def pad_shape(p):
        x, y, w, h = X(p['x']), Y(p['y']), u(p['w']), u(p['h'])
        layer = {'F': 1, 'B': 2, '*': 11}[p['layer']]
        hole = u(min(p['dw'], p['dh']) / 2) if p['dw'] else 0
        slot, slot_pts = 0, ''
        if p['dw'] and abs(p['dw'] - p['dh']) > 0.01:
            slot = u(max(p['dw'], p['dh']))
            d = (max(p['dw'], p['dh']) - min(p['dw'], p['dh'])) / 2
            slot_pts = pts([(p['x'] - d, p['y']), (p['x'] + d, p['y'])] if p['dw'] > p['dh']
                           else [(p['x'], p['y'] - d), (p['x'], p['y'] + d)])
        poly = ''
        if p['shape'] == 'rect':
            kind = 'RECT'
            hw, hh = p['w'] / 2, p['h'] / 2
            poly = pts([(p['x'] - hw, p['y'] - hh), (p['x'] + hw, p['y'] - hh), (p['x'] + hw, p['y'] + hh), (p['x'] - hw, p['y'] + hh)])
        elif abs(p['w'] - p['h']) < 0.01:
            kind = 'ELLIPSE'
        else:
            kind = 'OVAL'
            d = abs(p['w'] - p['h']) / 2
            poly = pts([(p['x'] - d, p['y']), (p['x'] + d, p['y'])] if p['w'] > p['h'] else [(p['x'], p['y'] - d), (p['x'], p['y'] + d)])
        plated = 'Y'
        return f"PAD~{kind}~{x}~{y}~{w}~{h}~{layer}~{p['net']}~{p['num']}~{hole}~{poly}~0~{gid()}~{slot}~{slot_pts}~{plated}~0"
    for part in b.parts:
        para = f"package`{os.path.basename(FPNAME[part['fp']])}`pre`{part['ref'].rstrip('0123456789')}`Value`{part['value']}`"
        if part['lcsc']:
            para += f"Supplier`LCSC`Supplier Part`{part['lcsc']}`"
        inner = [pad_shape(p) for p in part['pads']]
        lib = f"LIB~{X(part['x'])}~{Y(part['y'])}~{para}~{part['angle']}~~{gid()}~1~~0~0"
        shapes.append('#@$'.join([lib] + inner))
    for net, layer, p in tracks:
        shapes.append(f"TRACK~{u(width(net))}~{1 if layer == 'F' else 2}~{net}~{pts(p)}~{gid()}~0")
    for net, x, y in vias:
        shapes.append(f"VIA~{X(x)}~{Y(y)}~{u(0.6)}~{net}~{u(0.15)}~{gid()}~0")
    for x, y, d in b.holes:
        shapes.append(f"HOLE~{X(x)}~{Y(y)}~{u(d / 2)}~{gid()}~0")
    W, H = b.w, b.h
    shapes.append(f"TRACK~1~10~~{pts([(0, 0), (W, 0), (W, H), (0, H), (0, 0)])}~{gid()}~0")
    for side, line, wd in silk_lines(b):
        shapes.append(f"TRACK~{u(wd)}~{3 if side == 'F' else 4}~~{pts(line)}~{gid()}~0")
    colors = [(1, 'TopLayer', '#FF0000'), (2, 'BottomLayer', '#0000FF'), (3, 'TopSilkLayer', '#FFCC00'),
              (4, 'BottomSilkLayer', '#66CC33'), (5, 'TopPasteMaskLayer', '#808080'), (6, 'BottomPasteMaskLayer', '#800000'),
              (7, 'TopSolderMaskLayer', '#800080'), (8, 'BottomSolderMaskLayer', '#AA00FF'), (9, 'Ratlines', '#6464FF'),
              (10, 'BoardOutLine', '#FF00FF'), (11, 'Multi-Layer', '#C0C0C0'), (12, 'Document', '#FFFFFF')]
    return {'head': {'docType': '3', 'editorVersion': '6.5.40', 'newgId': True, 'c_para': {}, 'hasIdFlag': True},
            'canvas': f'CA~2400~2400~#000000~yes~#FFFFFF~10~1200~1200~line~1~mil~1~45~visible~0.5~{OX}~{OY}~0~yes',
            'shape': shapes, 'layers': [f'{i}~{n}~{c}~true~{"true" if i == 1 else "false"}~true~' for i, n, c in colors],
            'BBox': {'x': OX, 'y': OY, 'width': u(W), 'height': u(H)}, 'netColors': []}

def preview(b, tracks, vias, path):
    silk = silk_lines(b)
    wide = b.w > b.h
    fig, axes = plt.subplots(2 if wide else 1, 1 if wide else 2, figsize=(14, 14) if wide else (14, 13))
    for ax, side, title in zip(axes, 'FB', ('ЛИЦЕВАЯ сторона (кнопки и дисплей)', 'ОБРАТНАЯ сторона (вид снизу, SMD)')):
        ax.add_patch(Rectangle((0, 0), b.w, b.h, fc='#0b5d2a'))
        for net, layer, p in tracks:
            if layer == side:
                ax.plot(*zip(*p), color='#38a060', lw=width(net) * 4, solid_capstyle='round')
        for p in b.pads:
            if p['layer'] in (side, '*'):
                if p['shape'] == 'rect':
                    ax.add_patch(Rectangle((p['x'] - p['w'] / 2, p['y'] - p['h'] / 2), p['w'], p['h'], fc='#d8b34a', zorder=3))
                else:
                    ax.add_patch(matplotlib.patches.Ellipse((p['x'], p['y']), p['w'], p['h'], fc='#d8b34a', zorder=3))
                if p['dw']:
                    ax.add_patch(matplotlib.patches.Ellipse((p['x'], p['y']), p['dw'], p['dh'], fc='black', zorder=4))
        for x, y, d in b.holes:
            ax.add_patch(Circle((x, y), d / 2, fc='black', zorder=4))
        for s, line, w in silk:
            if s == side:
                ax.plot(*zip(*line), color='white', lw=0.8, zorder=5)
        ax.set_xlim(-2, b.w + 2); ax.set_ylim(b.h + 2, -8); ax.set_aspect('equal'); ax.set_title(title); ax.axis('off')
        if side == 'B':
            ax.invert_xaxis()
    fig.suptitle(f'{b.name}  {b.w}x{b.h} мм')
    fig.tight_layout()
    fig.savefig(path, dpi=110)
    plt.close(fig)

def tables(b, d):
    groups = {}
    for p in b.parts:
        key = (p['value'], os.path.basename(FPNAME[p['fp']]), p['lcsc'], p['smd'])
        groups.setdefault(key, []).append(p['ref'])
    for smd, fname in ((True, 'bom_factory_smd.csv'), (False, 'bom_solder_yourself.csv')):
        with open(f'{d}/{fname}', 'w', newline='', encoding='utf-8-sig') as f:
            w = csv.writer(f)
            w.writerow(['Comment', 'Designator', 'Footprint', 'LCSC Part #', 'Qty'])
            for (value, fp, lcsc, s), refs in groups.items():
                if s == smd:
                    w.writerow([value, ','.join(refs), fp, lcsc, len(refs)])
    with open(f'{d}/cpl_factory.csv', 'w', newline='') as f:
        w = csv.writer(f)
        w.writerow(['Designator', 'Mid X', 'Mid Y', 'Layer', 'Rotation'])
        for p in b.parts:
            if p['smd']:
                xs = [q['x'] for q in p['pads']]; ys = [q['y'] for q in p['pads']]
                w.writerow([p['ref'], f'{(min(xs) + max(xs)) / 2:.3f}mm', f'{-(min(ys) + max(ys)) / 2:.3f}mm',
                            'Bottom' if p['side'] == 'B' else 'Top', p['angle']])
    nets = {}
    for q in b.pads:
        if q['net']:
            nets.setdefault(q['net'], []).append(f"{q['ref']}.{q['num']}")
    with open(f'{d}/netlist.txt', 'w', encoding='utf-8') as f:
        for n in sorted(nets):
            f.write(f'{n}: {" ".join(dict.fromkeys(nets[n]))}\n')

from design import FP
FPNAME = {k: v.replace('.kicad_mod', '') for k, v in FP.items()}

if __name__ == '__main__':
    for v in VARIANTS:
        name = build(*v).name
        _, b, tr, vi, err = pickle.load(open(f'/tmp/{name}.pkl', 'rb'))
        assert not err
        d = f'{OUT}/{name}'
        os.makedirs(d, exist_ok=True)
        doc = easyeda(b, tr, vi)
        json.dump(doc, open(f'{d}/{name}.easyeda.json', 'w'), ensure_ascii=False)
        tables(b, d)
        preview(b, tr, vi, f'{d}/{name}.png')
        print(name, len(doc['shape']), 'объектов')
