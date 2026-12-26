"""Схема и размещение 8 вариантов платы FIFENYA. Координаты в мм, ось Y вниз, вид сверху (лицевая сторона)."""
import math, os, re

LIB = os.environ.get('FP_LIB', '/home/claude/libs')
KI = LIB + '/kicad-footprints'
ESP = LIB + '/kicad-libraries/footprints/Espressif.pretty'
FP = {
    'R': KI + '/Resistor_SMD.pretty/R_0603_1608Metric.kicad_mod',
    'C': KI + '/Capacitor_SMD.pretty/C_0603_1608Metric.kicad_mod',
    'C8': KI + '/Capacitor_SMD.pretty/C_0805_2012Metric.kicad_mod',
    'LED': KI + '/LED_SMD.pretty/LED_0603_1608Metric.kicad_mod',
    'USB': KI + '/Connector_USB.pretty/USB_C_Receptacle_HRO_TYPE-C-31-M-12.kicad_mod',
    'CHG': KI + '/Package_SO.pretty/SOIC-8-1EP_3.9x4.9mm_P1.27mm_EP2.41x3.3mm.kicad_mod',
    'SOT23': KI + '/Package_TO_SOT_SMD.pretty/SOT-23.kicad_mod',
    'SOT235': KI + '/Package_TO_SOT_SMD.pretty/SOT-23-5.kicad_mod',
    'SMA': KI + '/Diode_SMD.pretty/D_SMA.kicad_mod',
    'AMP': KI + '/Package_DFN_QFN.pretty/TQFN-16-1EP_3x3mm_P0.5mm_EP1.23x1.23mm.kicad_mod',
    'JST': KI + '/Connector_JST.pretty/JST_PH_B2B-PH-K_1x02_P2.00mm_Vertical.kicad_mod',
    'SOCK14': KI + '/Connector_PinSocket_2.54mm.pretty/PinSocket_1x14_P2.54mm_Vertical.kicad_mod',
    'HDR4': KI + '/Connector_PinHeader_2.54mm.pretty/PinHeader_1x04_P2.54mm_Vertical.kicad_mod',
    'HDR2': KI + '/Connector_PinHeader_2.54mm.pretty/PinHeader_1x02_P2.54mm_Vertical.kicad_mod',
    'SW6': KI + '/Button_Switch_THT.pretty/SW_PUSH_6mm.kicad_mod',
    'SW12': KI + '/Button_Switch_THT.pretty/SW_PUSH-12mm.kicad_mod',
    'SWRA': KI + '/Button_Switch_THT.pretty/SW_Tactile_SPST_Angled_PTS645Vx39-2LFS.kicad_mod',
    'SLIDE': KI + '/Button_Switch_THT.pretty/SW_CuK_OS102011MA1QN1_SPDT_Angled.kicad_mod',
    'WROOM': ESP + '/ESP32-S3-WROOM-1.kicad_mod',
    'DEVKIT': ESP + '/ESP32-S3-DevKitC.kicad_mod',
}

def parse_sexp(text):
    tok = re.findall(r'"(?:\\.|[^"\\])*"|\(|\)|[^\s()]+', text)
    stack = [[]]
    for t in tok:
        if t == '(':
            stack.append([])
        elif t == ')':
            x = stack.pop(); stack[-1].append(x)
        else:
            stack[-1].append(t.strip('"'))
    return stack[0][0]

_cache = {}
def footprint(key):
    """Список площадок из .kicad_mod: (номер, тип, форма, x, y, w, h, drill_w, drill_h)."""
    if key not in _cache:
        pads = []
        for n in parse_sexp(open(FP[key]).read()):
            if not (isinstance(n, list) and n and n[0] == 'pad'):
                continue
            num, kind, shape = n[1], n[2], n[3]
            d = {e[0]: e[1:] for e in n[4:] if isinstance(e, list)}
            layers = d.get('layers', [])
            if kind == 'smd' and not any('Cu' in l for l in layers):
                continue
            x, y = float(d['at'][0]), float(d['at'][1])
            ang = float(d['at'][2]) if len(d['at']) > 2 else 0
            w, h = float(d['size'][0]), float(d['size'][1])
            if round(ang) % 180 == 90:
                w, h = h, w
            dw = dh = 0
            if 'drill' in d:
                v = [a for a in d['drill'] if not isinstance(a, list)]
                if v and v[0] == 'oval':
                    dw, dh = float(v[1]), float(v[2])
                    if round(ang) % 180 == 90:
                        dw, dh = dh, dw
                elif v:
                    dw = dh = float(v[0])
            pads.append((num, kind, 'circle' if shape == 'circle' else 'oval' if shape == 'oval' else 'rect',
                         x, y, w, h, dw, dh))
        _cache[key] = pads
    return _cache[key]

_crt = {}
def courtyard(key):
    """Габарит детали по слою CrtYd (x0,y0,x1,y1 в координатах посадочного места)."""
    if key not in _crt:
        pts = []
        for n in parse_sexp(open(FP[key]).read()):
            if not (isinstance(n, list) and n and n[0].startswith('fp_')):
                continue
            d = {e[0]: e[1:] for e in n[1:] if isinstance(e, list)}
            if 'CrtYd' not in d.get('layer', [''])[0]:
                continue
            for k in ('start', 'end', 'center', 'mid'):
                if k in d:
                    pts.append((float(d[k][0]), float(d[k][1])))
            for e in d.get('pts', []):
                if isinstance(e, list) and e[0] == 'xy':
                    pts.append((float(e[1]), float(e[2])))
        _crt[key] = (min(p[0] for p in pts), min(p[1] for p in pts),
                     max(p[0] for p in pts), max(p[1] for p in pts)) if pts else None
    return _crt[key]

def rot(x, y, a):
    r = math.radians(a)
    c, s = round(math.cos(r), 9), round(math.sin(r), 9)
    return x * c + y * s, -x * s + y * c

class Board:
    def __init__(self, name, w, h):
        self.name, self.w, self.h = name, w, h
        self.parts, self.pads, self.holes, self.keepouts, self.labels = [], [], [], [], []

    def add(self, ref, fp, x, y, nets, value='', angle=0, side='F', lcsc='', at_center=False):
        """nets: {номер площадки: цепь}. side='B' — деталь на обратной стороне (зеркально по X)."""
        src = footprint(fp)
        if at_center:   # x,y — центр площадок, а не начало координат посадочного места
            pts = [rot(p[3], p[4], angle) for p in src]
            cx = (min(p[0] for p in pts) + max(p[0] for p in pts)) / 2
            cy = (min(p[1] for p in pts) + max(p[1] for p in pts)) / 2
            if side == 'B':
                cx = -cx
            x, y = x - cx, y - cy
        x, y = round(x * 10) / 10, round(y * 10) / 10
        part = dict(ref=ref, fp=fp, x=x, y=y, angle=angle, side=side, value=value, lcsc=lcsc, pads=[],
                    smd=all(p[1] == 'smd' or fp in ('USB',) for p in src))
        for num, kind, shape, px, py, pw, ph, dw, dh in src:
            rx, ry = rot(px, py, angle)
            if round(angle) % 180 == 90:
                pw, ph, dw, dh = ph, pw, dh, dw
            if side == 'B':
                rx = -rx
            px2, py2 = round(x + rx, 4), round(y + ry, 4)
            if kind == 'np_thru_hole':
                self.holes.append((px2, py2, max(dw, dh, pw)))
                continue
            pad = dict(ref=ref, num=num, shape=shape, x=px2, y=py2, w=pw, h=ph, dw=dw, dh=dh,
                       layer='*' if kind == 'thru_hole' else side, net=nets.get(num, ''))
            self.pads.append(pad); part['pads'].append(pad)
        c = courtyard(fp)
        if c:
            pts = [rot(cx_, cy_, angle) for cx_ in (c[0], c[2]) for cy_ in (c[1], c[3])]
            xs = [x + (-px if side == 'B' else px) for px, _ in pts]
            part['box'] = (min(xs), y + min(q for _, q in pts), max(xs), y + max(q for _, q in pts))
        if fp == 'WROOM':      # тепловая площадка из кусочков -> одна сплошная
            ep = [p for p in part['pads'] if p['num'] == '41']
            x0 = min(p['x'] - p['w'] / 2 for p in ep); x1 = max(p['x'] + p['w'] / 2 for p in ep)
            y0 = min(p['y'] - p['h'] / 2 for p in ep); y1 = max(p['y'] + p['h'] / 2 for p in ep)
            one = dict(ep[0], x=round((x0 + x1) / 2, 4), y=round((y0 + y1) / 2, 4), w=round(x1 - x0, 4),
                       h=round(y1 - y0, 4), dw=0, dh=0, layer=side, shape='rect')
            for p in ep:
                part['pads'].remove(p); self.pads.remove(p)
            part['pads'].append(one); self.pads.append(one)
        unknown = set(nets) - {p[0] for p in src}
        assert not unknown, (ref, unknown)
        self.parts.append(part)
        return part

# ---------------- схема ----------------
# GPIO ESP32-S3, как в esp32/main/board.h
GPIO = dict(LCD_CS=10, LCD_MOSI=11, LCD_SCK=12, LCD_MISO=13, LCD_DC=9, LCD_RST=8, LCD_LED=7, TOUCH_CS=38,
            SD_CS=39, SD_MOSI=40, SD_SCK=41, SD_MISO=42, I2S_BCLK=15, I2S_LRC=16, I2S_DIN=17, VBAT_ADC=4,
            BTN_UP=1, BTN_DOWN=2, BTN_LEFT=5, BTN_RIGHT=6, BTN_A=14, BTN_B=18, BTN_SELECT=21, BTN_START=47,
            BTN_MENU=48, BTN_L=3, BTN_R=46)
# номер вывода -> GPIO
MODULE_PIN = {4:4, 5:5, 6:6, 7:7, 8:15, 9:16, 10:17, 11:18, 12:8, 13:19, 14:20, 15:3, 16:46, 17:9, 18:10,
              19:11, 20:12, 21:13, 22:14, 23:21, 24:47, 25:48, 26:45, 27:0, 31:38, 32:39, 33:40, 34:41,
              35:42, 38:2, 39:1}
DEVKIT_PIN = {4:4, 5:5, 6:6, 7:7, 8:15, 9:16, 10:17, 11:18, 12:8, 13:3, 14:46, 15:9, 16:10, 17:11, 18:12,
              19:13, 20:14, 27:21, 28:47, 29:48, 35:38, 36:39, 37:40, 38:41, 39:42, 40:2, 41:1}
LCD_PINS = ['3V3', 'GND', 'LCD_CS', 'LCD_RST', 'LCD_DC', 'LCD_MOSI', 'LCD_SCK', 'LCD_LED', 'LCD_MISO',
            'LCD_SCK', 'TOUCH_CS', 'LCD_MOSI', 'LCD_MISO', '']
LCD_NAMES = 'VCC GND CS RST DC SDI SCK LED SDO TCK TCS TDI TDO IRQ'.split()
DISPLAY_PIN1_TOP = True   # проверить по своему модулю! False — если VCC у него снизу

def mcu_nets(table, shoulders):
    used = {g: n for n, g in GPIO.items() if shoulders or n not in ('BTN_L', 'BTN_R')}
    return {str(p): used[g] for p, g in table.items() if g in used}

def build(mount, form, shoulders):
    name = f'{"socket" if mount == "socket" else "module"}_{"horizontal" if form == "h" else "vertical"}{"_LR" if shoulders else ""}'
    top = 10 if shoulders else 0
    W, H = (180, 82) if form == 'h' else (100, 172)
    b = Board(name, W, H + top)
    refs = {}
    def R(prefix):
        refs[prefix] = refs.get(prefix, 0) + 1
        return f'{prefix}{refs[prefix]}'
    def two(prefix, fp, x, y, a, c, value, lcsc='', angle=0, side='B'):
        b.add(R(prefix), fp, x, y + top, {'1': a, '2': c}, value, angle, side, lcsc, at_center=True)
    def part(ref, fp, x, y, nets, value='', angle=0, side='B', lcsc=''):
        return b.add(ref, fp, x, y + top, nets, value, angle, side, lcsc, at_center=True)

    # --- дисплей: гребёнка на левом краю модуля 86x50 ---
    mx = (W - 86) / 2; my = 4
    order = LCD_PINS if DISPLAY_PIN1_TOP else LCD_PINS[::-1]
    names = LCD_NAMES if DISPLAY_PIN1_TOP else LCD_NAMES[::-1]
    nets = {str(i + 1): n for i, n in enumerate(order) if n}
    part('J1', 'SOCK14', mx + 1.9, my + 25, nets, 'дисплей 2.8" SPI (гнездо 1x14)', side='F')
    for i, t in enumerate(names):
        b.labels.append((mx + 3.6, my + 25 - 16.51 + i * 2.54 + top, t, 'F', 1.0))
    for hx in (3, 83):
        for hy in (3, 47):
            b.holes.append((mx + hx, my + hy + top, 4.2))
    b.labels.append((mx + 30, my + 24 + top, 'LCD 2.8 86x50', 'F', 1.6))

    # --- крепёж корпуса: M2.5 по углам ---
    for hx in (3.5, W - 3.5):
        for hy in (3.5, b.h - 3.5):
            b.holes.append((hx, hy, 2.7))

    # --- кнопки (лицевая сторона) ---
    def btn(ref, fp, x, y, net, label):
        part(ref, fp, x, y, {'1': net, '2': 'GND'}, label, side='F')
        b.labels.append((x - len(label) * 0.6, y + top + (8.6 if fp == 'SW12' else 5.4), label, 'F', 1.2))
    dx, dy = (22, 36) if form == 'h' else (22, 90)
    btn('SW1', 'SW6', dx, dy - 11, 'BTN_UP', 'UP');    btn('SW2', 'SW6', dx, dy + 11, 'BTN_DOWN', 'DOWN')
    btn('SW3', 'SW6', dx - 11, dy, 'BTN_LEFT', 'LEFT'); btn('SW4', 'SW6', dx + 11, dy, 'BTN_RIGHT', 'RIGHT')
    if form == 'h':
        btn('SW5', 'SW12', 167, 30, 'BTN_A', 'A'); btn('SW6', 'SW12', 150, 45, 'BTN_B', 'B')
        small = [(62, 61), (80, 61), (100, 61), (118, 61)]
    else:
        btn('SW5', 'SW12', 82, 84, 'BTN_A', 'A'); btn('SW6', 'SW12', 65, 98, 'BTN_B', 'B')
        small = [(36, 119), (60, 119), (36, 134), (60, 134)]
    for ref, pos, net, label in zip(('SW7', 'SW8', 'SW9', 'SW10'), small,
                                    ('BTN_SELECT', 'BTN_START', 'BTN_MENU', 'EN'), ('SELECT', 'START', 'MENU', 'RESET')):
        btn(ref, 'SW6', pos[0], pos[1], net, label)
    if shoulders:
        for ref, x, net in (('SW11', 13, 'BTN_L'), ('SW12', W - 13, 'BTN_R')):
            b.add(ref, 'SWRA', x, 5.2, {'1': net, '2': 'GND'}, net[-1] + ' (курок)', 0, 'F', at_center=True)
            b.labels.append((x - 0.6, 11.5, net[-1], 'F', 1.6))

    # --- питание: USB-C, заряд 500 мА, разделение нагрузки, стабилизатор 3V3 ---
    cx, by = W / 2, H          # нижний край платы
    ux = cx - 24 if form == 'h' else cx
    usb = {'A1': 'GND', 'B12': 'GND', 'A12': 'GND', 'B1': 'GND', 'A4': 'VBUS', 'B9': 'VBUS', 'A9': 'VBUS',
           'B4': 'VBUS', 'A5': 'CC1', 'B5': 'CC2', 'S1': 'GND'}
    if mount == 'module':
        usb.update({'A6': 'USB_DP', 'B6': 'USB_DP', 'A7': 'USB_DN', 'B7': 'USB_DN'})
    b.add('J2', 'USB', ux, by - 3.7 + top, usb, 'USB-C', 0, 'B', 'C165948')
    two('R', 'R', ux - 8, by - 4, 'CC1', 'GND', '5.1k', 'C23186', angle=90)
    two('R', 'R', ux + 8, by - 4, 'CC2', 'GND', '5.1k', 'C23186', angle=90)
    if form == 'h':
        chg = (cx - 36, by - 16); share = (cx - 14, by - 13); ldo = (cx + 4, by - 11)
        jst = (cx + 18, by - 6); sw = (cx + 34, by - 4.5); amp = (cx + 36, by - 39)
        spk = (cx + 36, by - 29); div = (cx + 16, by - 17); leds = (cx - 46, by - 6)
    else:
        chg = (20, by - 22); share = (38, by - 20); ldo = (64, by - 20)
        jst = (82, by - 8); sw = (20, by - 4.5); amp = (48, by - 70)
        spk = (80, by - 62); div = (80, by - 24); leds = (68, by - 6)
    x, y = chg
    part('U1', 'CHG', x, y, {'1': 'GND', '2': 'PROG', '3': 'GND', '4': 'VBUS', '5': 'BAT', '6': 'STDBY_N',
                             '7': 'CHRG_N', '8': 'VBUS', '9': 'GND'}, 'TP4056', lcsc='C16581')
    two('R', 'R', x - 7, y - 2, 'PROG', 'GND', '2.4k', 'C22940', angle=90)
    two('C', 'C8', x + 7, y - 3, 'VBUS', 'GND', '10uF', 'C15850', angle=90)
    two('C', 'C8', x + 7, y + 3, 'BAT', 'GND', '10uF', 'C15850', angle=90)
    lx, ly = leds
    two('D', 'LED', lx, ly - 4, 'CHG_K', 'CHRG_N', 'LED red (заряд)', 'C2286')
    two('D', 'LED', lx, ly, 'FUL_K', 'STDBY_N', 'LED green (готово)', 'C72043')
    two('R', 'R', lx + 5, ly - 4, 'VBUS', 'CHG_K', '1k', 'C21190')
    two('R', 'R', lx + 5, ly, 'VBUS', 'FUL_K', '1k', 'C21190')
    # светодиоды: вывод 1 посадочного места — катод
    for p in b.pads:
        if p['ref'] in ('D1', 'D2'):
            anode = 'CHG_K' if p['ref'] == 'D1' else 'FUL_K'
            cathode = 'CHRG_N' if p['ref'] == 'D1' else 'STDBY_N'
            p['net'] = cathode if p['num'] == '1' else anode
    x, y = share
    part('Q1', 'SOT23', x, y, {'1': 'VBUS', '2': 'SYS', '3': 'BAT'}, 'AO3401A (P-MOSFET)', lcsc='C15127')
    part('D3', 'SMA', x, y + 5, {'1': 'SYS', '2': 'VBUS'}, 'SS34 (1 = катод)', lcsc='C8678')
    two('R', 'R', x - 5, y, 'VBUS', 'GND', '100k', 'C25803', angle=90)
    x, y = ldo
    part('U2', 'SOT235', x, y, {'1': 'SYS', '2': 'GND', '3': 'PWR_EN', '5': '3V3_REG'}, 'TLV75733PDBV 3.3V 1A', lcsc='C485517')
    two('C', 'C8', x - 4, y, 'SYS', 'GND', '10uF', 'C15850', angle=90)
    two('C', 'C8', x + 4, y, '3V3_REG', 'GND', '10uF', 'C15850', angle=90)
    two('R', 'R', x, y - 4, 'PWR_EN', 'GND', '100k', 'C25803')
    part('J3', 'JST', jst[0], jst[1], {'1': 'BAT', '2': 'GND'}, 'LiPo 3.7V с защитой (JST PH)', side='B')
    b.labels.append((jst[0] - 4, jst[1] - 5 + top, '+BAT-', 'B', 1.2))
    part('SW13', 'SLIDE', sw[0], sw[1], {'1': 'SYS', '2': 'PWR_EN', '3': 'GND'}, 'выключатель питания', side='B')
    x, y = div
    two('R', 'R', x, y, 'BAT', 'VBAT_ADC', '100k', 'C25803', angle=90)
    two('R', 'R', x + 3, y, 'VBAT_ADC', 'GND', '100k', 'C25803', angle=90)
    two('C', 'C', x + 6, y, 'VBAT_ADC', 'GND', '100nF', 'C14663', angle=90)

    # --- звук ---
    x, y = amp
    a = {'1': 'I2S_DIN', '3': 'GND', '4': 'AMP_SD', '7': 'SYS', '8': 'SYS', '9': 'SPK_P', '10': 'SPK_N',
         '11': 'GND', '14': 'I2S_LRC', '15': 'GND', '16': 'I2S_BCLK', '17': 'GND'}
    part('U3', 'AMP', x, y, a, 'MAX98357A', lcsc='C910544')
    two('C', 'C8', x - 5, y, 'SYS', 'GND', '10uF', 'C15850', angle=90)
    two('C', 'C', x + 5, y, 'SYS', 'GND', '100nF', 'C14663', angle=90)
    two('R', 'R', x, y - 5, 'AMP_SD', '3V3', '100k', 'C25803')
    part('J4', 'JST', spk[0], spk[1], {'1': 'SPK_P', '2': 'SPK_N'}, 'динамик 4-8 Ом (JST PH)', side='B')
    b.labels.append((spk[0] - 2, spk[1] - 5 + top, 'SPK', 'B', 1.2))

    # --- SD: провода к контактам SD на модуле дисплея ---
    sd = (mx + 14, 52) if form == 'h' else (12, 66)
    part('J5', 'HDR4', sd[0], sd[1], {'1': 'SD_CS', '2': 'SD_MOSI', '3': 'SD_SCK', '4': 'SD_MISO'},
         'SD: CS MOSI SCK MISO', angle=90)
    b.labels.append((sd[0] - 6, sd[1] - 3 + top, 'SD CS MOSI SCK MISO', 'B', 1.0))

    # --- МК ---
    if mount == 'module':
        pins = mcu_nets(MODULE_PIN, shoulders)
        pins.update({'1': 'GND', '2': '3V3', '3': 'EN', '13': 'USB_DN', '14': 'USB_DP', '27': 'BOOT',
                     '40': 'GND', '41': 'GND'})
        # антенна у верхнего края: от начала координат модуля до края антенны 15.75 мм
        ox = W / 2
        b.add('U4', 'WROOM', ox, 15.8, pins, 'ESP32-S3-WROOM-1-N16R8', 0, 'B', 'C2913202')
        b.keepouts.append((ox - 24, 0, ox + 24, 7.0) if not shoulders else (ox - 24, 0, ox + 24, 7.0))
        kx = ox - 16
        two('R', 'R', kx, 12, '3V3', 'EN', '10k', 'C25804', angle=90)
        two('C', 'C', kx, 17, 'EN', 'GND', '1uF', 'C15849', angle=90)
        two('C', 'C8', kx, 23, '3V3', 'GND', '22uF', 'C45783', angle=90)
        two('C', 'C', kx + 3, 23, '3V3', 'GND', '100nF', 'C14663', angle=90)
        boot = (cx + 48, H - 8) if form == 'h' else (30, 66)
        part('SW14', 'SW6', boot[0], boot[1], {'1': 'BOOT', '2': 'GND'}, 'BOOT', side='B')
        b.labels.append((boot[0] - 2, boot[1] + 4 + top, 'BOOT', 'B', 1.2))
        # вся плата питается напрямую от стабилизатора
        for p in b.pads:
            if p['net'] == '3V3_REG':
                p['net'] = '3V3'
    else:
        pins = mcu_nets(DEVKIT_PIN, shoulders)
        pins.update({'1': '3V3', '2': '3V3', '3': 'EN', '22': 'GND', '23': 'GND', '24': 'GND', '44': 'GND'})
        # плата лежит горизонтально под дисплеем, USB смотрит вправо
        b.add('U4', 'DEVKIT', W / 2, 30, pins, 'ESP32-S3-DevKitC-1 (два гнезда 1x22)', 90, 'B', at_center=True)
        jx, jy = (cx + 8, 52) if form == 'h' else (62, 66)
        part('JP1', 'HDR2', jx, jy, {'1': '3V3_REG', '2': '3V3'}, 'перемычка 3V3 (снять при прошивке по USB)', angle=90)
        b.labels.append((jx - 5, jy - 3 + top, '3V3 JUMPER', 'B', 1.0))
    b.labels.append((W / 2 - 14, H - 27 + top if form == 'h' else 46 + top, 'FIFENYA ' + name.upper().replace('_', ' '), 'B', 1.4))
    return b

VARIANTS = [(m, f, s) for m in ('socket', 'module') for f in ('h', 'v') for s in (False, True)]
