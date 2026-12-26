"""Картинка собранных корпусов (простой z-буфер, без внешних программ)."""
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from case import shells
from manifold3d import Manifold

def tris(m):
    mesh = m.to_mesh()
    return np.array(mesh.vert_properties)[:, :3][np.array(mesh.tri_verts)]

def render(parts, ax, ay, size=(800, 560), scale=3.6):
    a, b = np.radians(ax), np.radians(ay)
    Rz = np.array([[np.cos(b), -np.sin(b), 0], [np.sin(b), np.cos(b), 0], [0, 0, 1]])
    Rx = np.array([[1, 0, 0], [0, np.cos(a), -np.sin(a)], [0, np.sin(a), np.cos(a)]])
    R = Rx @ Rz
    allv = np.concatenate([tris(m) for m, _ in parts]).reshape(-1, 3)
    c = (allv.min(0) + allv.max(0)) / 2
    W, H = size
    img = np.full((H, W, 3), 245, np.uint8); zb = np.full((H, W), -1e9)
    light = np.array([-0.3, 0.45, 0.84])
    for m, col in parts:
        for t in tris(m):
            v = (t - c) @ R.T
            n = np.cross(v[1] - v[0], v[2] - v[0]); ln = np.linalg.norm(n)
            if ln < 1e-9 or n[2] <= 0:
                continue
            shade = 0.45 + 0.55 * max(0, n @ light / ln)
            p = np.c_[W / 2 + v[:, 0] * scale, H / 2 - v[:, 1] * scale]
            x0, y0 = np.floor(p.min(0)).astype(int); x1, y1 = np.ceil(p.max(0)).astype(int)
            x0, y0 = max(x0, 0), max(y0, 0); x1, y1 = min(x1, W - 1), min(y1, H - 1)
            if x1 < x0 or y1 < y0:
                continue
            gx, gy = np.meshgrid(np.arange(x0, x1 + 1), np.arange(y0, y1 + 1))
            d = (p[1, 1] - p[2, 1]) * (p[0, 0] - p[2, 0]) + (p[2, 0] - p[1, 0]) * (p[0, 1] - p[2, 1])
            if abs(d) < 1e-9:
                continue
            l0 = ((p[1, 1] - p[2, 1]) * (gx - p[2, 0]) + (p[2, 0] - p[1, 0]) * (gy - p[2, 1])) / d
            l1 = ((p[2, 1] - p[0, 1]) * (gx - p[2, 0]) + (p[0, 0] - p[2, 0]) * (gy - p[2, 1])) / d
            l2 = 1 - l0 - l1
            z = l0 * v[0, 2] + l1 * v[1, 2] + l2 * v[2, 2]
            ok = (l0 >= -1e-6) & (l1 >= -1e-6) & (l2 >= -1e-6) & (z > zb[y0:y1 + 1, x0:x1 + 1])
            zb[y0:y1 + 1, x0:x1 + 1][ok] = z[ok]
            img[y0:y1 + 1, x0:x1 + 1][ok] = (np.array(col) * shade).astype(np.uint8)
    return Image.fromarray(img)

def assembled(v):
    b, front, back, caps = shells(v)
    parts = [(front, (215, 215, 222)), (back, (150, 150, 165))]
    for name, m in caps:
        parts.append((m, (210, 50, 60) if name in ('A', 'B', 'SW11', 'SW12') else (60, 60, 75)))
    return b, parts

if __name__ == '__main__':
    sheet = Image.new('RGB', (1600, 1200), (245, 245, 245))
    _, h = assembled(('module', 'h', True))
    sheet.paste(render(h, -30, 0), (0, 0)); sheet.paste(render(h, -55, 155), (800, 0))
    _, s = assembled(('socket', 'v', True))
    sheet.paste(render(s, -25, 0, (800, 640), 3.1), (0, 560)); sheet.paste(render(s, -45, -30, (800, 640), 3.1), (800, 560))
    sheet.save('../enclosure/preview.png')
