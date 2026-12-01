#!/usr/bin/env python3
"""Generates wiring diagrams (SVG + PNG) for ESP32 Mini TV. Requires: pip install cairosvg"""
import os, cairosvg
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
FONT = "Inter, 'Noto Sans', 'DejaVu Sans', Arial, sans-serif"
MONO = "'JetBrains Mono', 'DejaVu Sans Mono', monospace"
C = dict(v33='#e11d48', v5='#f97316', gnd='#1f2937', scl='#eab308', sda='#2563eb', cs='#ea580c', dc='#16a34a',
         rst='#9333ea', bl='#0891b2', bclk='#d97706', lrc='#059669', din='#4f46e5', spkp='#dc2626', spkn='#111827')

def esc(t): return t.replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;')
def text(x, y, t, size=16, fill='#111827', weight=500, anchor='start', font=FONT, extra=''):
    return f'<text x="{x}" y="{y}" font-family="{font}" font-size="{size}" font-weight="{weight}" fill="{fill}" text-anchor="{anchor}" {extra}>{esc(t)}</text>'

def defs():
    return '''<defs>
<filter id="sh" x="-10%" y="-10%" width="120%" height="130%"><feDropShadow dx="0" dy="8" stdDeviation="10" flood-color="#0f172a" flood-opacity=".18"/></filter>
<linearGradient id="bg" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#f8fafc"/><stop offset="1" stop-color="#eef2f7"/></linearGradient>
<linearGradient id="scr" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#0b1220"/><stop offset="1" stop-color="#1e293b"/></linearGradient>
<radialGradient id="cone" cx=".5" cy=".5" r=".5"><stop offset="0" stop-color="#94a3b8"/><stop offset=".55" stop-color="#475569"/><stop offset="1" stop-color="#1e293b"/></radialGradient>
</defs>'''

def frame(w, h, title, sub):
    return [f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}">', defs(),
            f'<rect width="{w}" height="{h}" fill="url(#bg)"/>',
            text(60, 70, title, 34, '#0f172a', 750), text(60, 104, sub, 18, '#64748b', 450),
            text(w - 60, h - 28, 'github.com/MihailPirogov/esp32-mini-tv', 14, '#94a3b8', 500, 'end')]

def pin(x, y, label, side, lbl_fill='#e2e8f0'):
    """header pad at (x,y); label drawn inside the board on `side` ('l' = label left of pad)."""
    s = [f'<circle cx="{x}" cy="{y}" r="9" fill="#d4a017" stroke="#8a6a0a" stroke-width="2"/>',
         f'<circle cx="{x}" cy="{y}" r="3.5" fill="#3b2f0a"/>']
    if side == 'l': s.append(text(x - 20, y + 6, label, 16, lbl_fill, 650, 'end', MONO))
    else: s.append(text(x + 20, y + 6, label, 16, lbl_fill, 650, 'start', MONO))
    return s

def esp32(x, y, step=52):
    """ESP32-S3-Zero, USB-C up. Returns svg parts and pin coordinates."""
    w, h = 250, 9 * step + 120
    s = [f'<g filter="url(#sh)"><rect x="{x}" y="{y}" width="{w}" height="{h}" rx="18" fill="#111827"/></g>',
         f'<rect x="{x+6}" y="{y+6}" width="{w-12}" height="{h-12}" rx="14" fill="none" stroke="#334155" stroke-width="2"/>',
         f'<rect x="{x+w/2-34}" y="{y-14}" width="68" height="34" rx="10" fill="#cbd5e1" stroke="#64748b" stroke-width="2"/>',
         f'<rect x="{x+w/2-22}" y="{y-4}" width="44" height="12" rx="5" fill="#475569"/>',
         f'<rect x="{x+w/2-42}" y="{y+h/2-60}" width="84" height="84" rx="6" fill="#1f2937" stroke="#475569" stroke-width="2"/>',
         text(x + w / 2, y + h / 2 - 22, 'ESP32-S3', 15, '#cbd5e1', 700, 'middle'),
         text(x + w / 2, y + h / 2 - 2, 'FH4R2', 12, '#94a3b8', 500, 'middle', MONO),
         text(x + w / 2, y + h - 30, 'ESP32-S3-Zero', 18, '#f8fafc', 750, 'middle'),
         text(x + w / 2, y + h - 12, 'USB-C · 4 MB flash · 2 MB PSRAM', 11, '#94a3b8', 500, 'middle')]
    left = ['5V', 'GND', '3V3', 'GP1', 'GP2', 'GP3', 'GP4', 'GP5', 'GP6']
    right = ['TX', 'RX', 'GP13', 'GP12', 'GP11', 'GP10', 'GP9', 'GP8', 'GP7']
    P = {}
    for i, n in enumerate(left):
        py = y + 60 + i * step; s += pin(x + 22, py, n, 'r'); P['L' + n] = (x + 22, py)
    for i, n in enumerate(right):
        py = y + 60 + i * step; s += pin(x + w - 22, py, n, 'l'); P['R' + n] = (x + w - 22, py)
    return s, P, (w, h)

def st7789(x, y, step=52):
    names = ['GND', 'VCC', 'SCL', 'SDA', 'RES', 'DC', 'CS', 'BLK']
    w, h = 400, len(names) * step + 100
    s = [f'<g filter="url(#sh)"><rect x="{x}" y="{y}" width="{w}" height="{h}" rx="16" fill="#1d4ed8"/></g>',
         f'<rect x="{x+110}" y="{y+40}" width="{w-140}" height="{h-80}" rx="26" fill="#0f172a"/>',
         f'<rect x="{x+122}" y="{y+52}" width="{w-164}" height="{h-104}" rx="20" fill="url(#scr)"/>',
         text(x + 110 + (w - 140) / 2, y + h / 2 - 8, 'ST7789V', 24, '#e2e8f0', 750, 'middle'),
         text(x + 110 + (w - 140) / 2, y + h / 2 + 20, '1.69" · 240×280', 16, '#94a3b8', 550, 'middle'),
         text(x + 110 + (w - 140) / 2, y + h / 2 + 44, 'SPI IPS', 14, '#64748b', 550, 'middle')]
    P = {}
    for i, n in enumerate(names):
        py = y + 60 + i * step; s += pin(x + 24, py, n, 'r', '#dbeafe'); P[n] = (x + 24, py)
    return s, P, (w, h)

def max98357(x, y, step=52):
    names = ['LRC', 'BCLK', 'DIN', 'GAIN', 'SD', 'GND', 'VIN']
    w, h = 230, len(names) * step + 80
    s = [f'<g filter="url(#sh)"><rect x="{x}" y="{y}" width="{w}" height="{h}" rx="16" fill="#4c1d95"/></g>',
         f'<rect x="{x+40}" y="{y+h/2-34}" width="60" height="60" rx="6" fill="#1e1b4b" stroke="#6d28d9" stroke-width="2"/>',
         text(x + 70, y + h / 2 + 2, 'MAX', 13, '#c4b5fd', 700, 'middle'),
         text(x + 70, y + h - 22, 'MAX98357A', 17, '#f5f3ff', 750, 'middle'),
         f'<rect x="{x-26}" y="{y+h/2-62}" width="40" height="124" rx="6" fill="#16a34a" stroke="#14532d" stroke-width="2"/>']
    P = {}
    for i, n in enumerate(names):
        py = y + 50 + i * step; s += pin(x + w - 24, py, n, 'l', '#ede9fe'); P[n] = (x + w - 24, py)
    for k, (n, dy) in enumerate([('+', -30), ('−', 30)]):
        py = y + h / 2 + dy
        s += [f'<circle cx="{x-6}" cy="{py}" r="11" fill="#d1d5db" stroke="#4b5563" stroke-width="2"/>',
              f'<line x1="{x-12}" y1="{py}" x2="{x}" y2="{py}" stroke="#4b5563" stroke-width="3"/>',
              text(x + 26, py + 7, n, 22, '#f5f3ff', 800, 'middle')]
        P['OUT' + n] = (x - 6, py)
    return s, P, (w, h)

def speaker(cx, cy, r=78):
    return [f'<g filter="url(#sh)"><rect x="{cx-r-8}" y="{cy-r-8}" width="{2*r+16}" height="{2*r+16}" rx="18" fill="#334155"/></g>',
            f'<circle cx="{cx}" cy="{cy}" r="{r}" fill="url(#cone)" stroke="#0f172a" stroke-width="3"/>',
            f'<circle cx="{cx}" cy="{cy}" r="{r*0.32}" fill="#1e293b" stroke="#64748b" stroke-width="2"/>',
            text(cx, cy + r + 44, 'YDSB-2828', 17, '#0f172a', 750, 'middle'),
            text(cx, cy + r + 66, '4 Ω · 2 W · 28×28 mm', 14, '#64748b', 500, 'middle')]

def wire(p1, p2, color, bend=None, dash=False):
    (x1, y1), (x2, y2) = p1, p2
    b = bend if bend is not None else max(120, abs(x2 - x1) * 0.45)
    sx = 1 if x2 > x1 else -1
    d = f'M{x1},{y1} C{x1+sx*b},{y1} {x2-sx*b},{y2} {x2},{y2}'
    da = ' stroke-dasharray="14 10"' if dash else ''
    return [f'<path d="{d}" fill="none" stroke="#ffffff" stroke-width="12" stroke-linecap="round"/>',
            f'<path d="{d}" fill="none" stroke="{color}" stroke-width="6" stroke-linecap="round"{da}/>']

def ortho(pts, color, r=22):
    """orthogonal polyline with rounded corners"""
    d = f'M{pts[0][0]},{pts[0][1]}'
    for i in range(1, len(pts) - 1):
        (ax, ay), (bx, by), (cx, cy) = pts[i - 1], pts[i], pts[i + 1]
        def towards(px, py, qx, qy, dist):
            L = max(1, ((qx - px) ** 2 + (qy - py) ** 2) ** .5); dd = min(dist, L / 2)
            return px + (qx - px) / L * dd, py + (qy - py) / L * dd
        p = towards(bx, by, ax, ay, r); q = towards(bx, by, cx, cy, r)
        d += f' L{p[0]:.1f},{p[1]:.1f} Q{bx},{by} {q[0]:.1f},{q[1]:.1f}'
    d += f' L{pts[-1][0]},{pts[-1][1]}'
    return [f'<path d="{d}" fill="none" stroke="#ffffff" stroke-width="12" stroke-linecap="round" stroke-linejoin="round"/>',
            f'<path d="{d}" fill="none" stroke="{color}" stroke-width="6" stroke-linecap="round" stroke-linejoin="round"/>']

def tag(x, y, t, color):
    w = 14 + len(t) * 9.2
    return [f'<rect x="{x-w/2}" y="{y-15}" width="{w}" height="30" rx="15" fill="#ffffff" stroke="{color}" stroke-width="2.5"/>',
            text(x, y + 6, t, 15, '#0f172a', 700, 'middle', MONO)]

def table(x, y, title, rows, colw=(150, 150), color_key=None):
    rh = 36; w = max(sum(colw) + 40, len(title) * 10.5 + 40); h = 58 + rh * len(rows) + 12
    s = [f'<g filter="url(#sh)"><rect x="{x}" y="{y}" width="{w}" height="{h}" rx="16" fill="#ffffff"/></g>',
         text(x + 20, y + 36, title, 18, '#0f172a', 750)]
    for i, (a, b, col) in enumerate(rows):
        yy = y + 58 + i * rh
        if i % 2 == 0: s.append(f'<rect x="{x+10}" y="{yy}" width="{w-20}" height="{rh}" rx="8" fill="#f1f5f9"/>')
        s.append(f'<rect x="{x+20}" y="{yy+12}" width="22" height="12" rx="6" fill="{col}"/>')
        s.append(text(x + 52, yy + 24, a, 15, '#0f172a', 650, 'start', MONO))
        s.append(text(x + 40 + colw[0], yy + 24, '→  ' + b, 15, '#334155', 600, 'start', MONO))
    return s, (w, h)

def note(x, y, lines, color='#b45309', bg='#fffbeb'):
    h = 24 + 26 * len(lines); w = max(len(l) for l in lines) * 8.6 + 40
    s = [f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="14" fill="{bg}" stroke="{color}" stroke-width="2"/>']
    for i, l in enumerate(lines): s.append(text(x + 20, y + 32 + i * 26, l, 15, '#451a03', 550))
    return s

def save(name, parts):
    svg = '\n'.join(parts + ['</svg>'])
    p = os.path.join(OUT, name + '.svg'); open(p, 'w', encoding='utf-8').write(svg)
    cairosvg.svg2png(bytestring=svg.encode(), write_to=os.path.join(OUT, name + '.png'), scale=1.0)
    print('wrote', p)

DISP = [('VCC', '3V3', 'v33'), ('GND', 'GND', 'gnd'), ('SDA', 'GPIO11', 'sda'), ('SCL', 'GPIO12', 'scl'),
        ('CS', 'GPIO10', 'cs'), ('DC', 'GPIO9', 'dc'), ('RES', 'GPIO8', 'rst'), ('BLK', 'GPIO7', 'bl')]
AMP = [('VIN', '5V', 'v5'), ('GND', 'GND', 'gnd'), ('BCLK', 'GPIO4', 'bclk'), ('LRC', 'GPIO5', 'lrc'),
       ('DIN', 'GPIO6', 'din'), ('SD', '— (not connected)', 'gnd'), ('GAIN', '— (9 dB)', 'gnd')]

def display_wires(E, D, ex, ew, eh, dx):
    s = []
    m = {'SCL': 'RGP12', 'SDA': 'RGP11', 'CS': 'RGP10', 'DC': 'RGP9', 'RES': 'RGP8', 'BLK': 'RGP7'}
    for n, ep in m.items():
        s += wire(E[ep], D[n], C[{'SCL': 'scl', 'SDA': 'sda', 'CS': 'cs', 'DC': 'dc', 'RES': 'rst', 'BLK': 'bl'}[n]])
    # power: from left header around the top of the board
    top = E['L5V'][1] - 110
    for k, (src, dst, col) in enumerate([('L3V3', 'VCC', 'v33'), ('LGND', 'GND', 'gnd')]):
        x0, y0 = E[src]; o = 1 - k; lx = ex - 30 - o * 22; ty = top - 40 - o * 22
        xm = dx - 60 - o * 24
        s += ortho([(x0, y0), (lx, y0), (lx, ty), (xm, ty), (xm, D[dst][1]), D[dst]], C[col])
    return s

def amp_wires(A, E, ampx, ex):
    s = []
    for a, e, col in [('LRC', 'LGP5', 'lrc'), ('BCLK', 'LGP4', 'bclk'), ('DIN', 'LGP6', 'din'), ('GND', 'LGND', 'gnd'), ('VIN', 'L5V', 'v5')]:
        s += wire(A[a], E[e], C[col])
    return s

def speaker_wires(A, scx, scy, r=78):
    s = []
    for n, dy, col in [('+', -30, 'spkp'), ('−', 30, 'spkn')]:
        x2, y2 = A['OUT' + n]
        s += wire((scx + r + 8, scy + dy), (x2, y2), C[col], bend=60)
    return s

def gen_display():
    W, H = 1600, 1120
    s = frame(W, H, 'Дисплей ST7789 → ESP32-S3-Zero', 'Display wiring · SPI · 3.3 V logic and power')
    ex, ey = 300, 230
    e, E, (ew, eh) = esp32(ex, ey); dx, dy = 1020, 250
    d, D, (dw, dh) = st7789(dx, dy)
    s += display_wires(E, D, ex, ew, eh, dx) + e + d
    t1, _ = table(760, 840, 'Дисплей → плата', [(a, b, C[c]) for a, b, c in DISP[:4]], (70, 150))
    t2, _ = table(1060, 840, 'Display → board', [(a, b, C[c]) for a, b, c in DISP[4:]], (70, 150))
    s += t1 + t2
    s += note(60, 860, ['Питание дисплея — 3V3 (не 5V).', 'Названия выводов у разных продавцов отличаются:',
                        'SDA = MOSI, SCL = SCLK, RES = RST, BLK = BL / LED.', 'Pin names vary: SDA=MOSI, SCL=SCLK, RES=RST, BLK=BL.'])
    save('wiring-display', s)

def gen_amp():
    W, H = 1600, 1120
    s = frame(W, H, 'Усилитель MAX98357A → ESP32-S3-Zero', 'Audio wiring · I2S · 5 V power · speaker only on amp outputs + / −')
    ex, ey = 1100, 200
    e, E, (ew, eh) = esp32(ex, ey)
    ax, ay = 640, 240; a, A, (aw, ah) = max98357(ax, ay)
    scx, scy = 280, ay + ah / 2
    s += amp_wires(A, E, ax, ex) + speaker_wires(A, scx, scy) + e + a + speaker(scx, scy)
    t, _ = table(60, 820, 'Усилитель → плата / Amp → board', [(a_, b, C[c]) for a_, b, c in AMP[:5]], (80, 130))
    s += t
    s += note(470, 840, ['GAIN не подключён → усиление 9 дБ (GAIN → GND = 12 дБ, громче).',
                         'SD не подключён (или на VIN) → моно, сумма L+R.',
                         'Динамик — только на выходы + и − усилителя, НЕ на GND!',
                         'GAIN floating = 9 dB · SD floating = mono L+R · speaker to +/− only.'])
    save('wiring-amp', s)

def gen_full():
    W, H = 2000, 1150
    s = frame(W, H, 'ESP32 Mini TV — полная схема подключения', 'Full wiring: MAX98357A + speaker  ·  ESP32-S3-Zero  ·  ST7789 1.69" 240×280')
    ex, ey = 870, 260
    e, E, (ew, eh) = esp32(ex, ey)
    ax, ay = 450, 300; a, A, (aw, ah) = max98357(ax, ay)
    scx, scy = 190, ay + ah / 2
    dx, dy = 1450, 280; d, D, (dw, dh) = st7789(dx, dy)
    # display power: from left header (3V3/GND) over the top
    s += amp_wires(A, E, ax, ex) + speaker_wires(A, scx, scy)
    m = {'SCL': ('RGP12', 'scl'), 'SDA': ('RGP11', 'sda'), 'CS': ('RGP10', 'cs'), 'DC': ('RGP9', 'dc'), 'RES': ('RGP8', 'rst'), 'BLK': ('RGP7', 'bl')}
    for n, (ep, col) in m.items(): s += wire(E[ep], D[n], C[col])
    top = ey - 60
    for k, (src, dst, col) in enumerate([('L3V3', 'VCC', 'v33'), ('LGND', 'GND', 'gnd')]):
        x0, y0 = E[src]; o = 1 - k; lx = ex - 40 - o * 24; ty = top - 40 - o * 24; xm = dx - 70 - o * 26
        s += ortho([(x0, y0), (lx, y0), (lx, ty), (xm, ty), (xm, D[dst][1]), D[dst]], C[col])
    s += e + a + d + speaker(scx, scy)
    t1, _ = table(60, 870, 'Аудио / Audio', [(x, y, C[c]) for x, y, c in AMP[:5]], (70, 130))
    t2, _ = table(1150, 870, 'Дисплей / Display', [(x, y, C[c]) for x, y, c in DISP[:4]], (60, 130))
    t3, _ = table(1500, 870, ' ', [(x, y, C[c]) for x, y, c in DISP[4:]], (60, 130))
    s += t1 + t2 + t3
    s += note(500, 890, ['Питание: USB-C 5 В, блок ≥ 1 А.', 'Усилитель — от 5V, дисплей — от 3V3.',
                         'Динамик только на + / − MAX98357A.', 'GAIN, SD — не подключены (9 дБ, моно).'])
    save('wiring-full', s)

def box(x, y, w, h, title, sub, fill, icon=''):
    s = [f'<g filter="url(#sh)"><rect x="{x}" y="{y}" width="{w}" height="{h}" rx="22" fill="{fill}"/></g>',
         text(x + w / 2, y + h / 2 - 6 + (14 if not sub else 0), title, 22, '#ffffff', 750, 'middle')]
    for i, l in enumerate(sub): s.append(text(x + w / 2, y + h / 2 + 22 + i * 21, l, 15, '#e2e8f0', 500, 'middle'))
    return s

def arrow(x1, y1, x2, y2, label='', color='#334155', sub=''):
    s = [f'<line x1="{x1}" y1="{y1}" x2="{x2-14}" y2="{y2}" stroke="{color}" stroke-width="5" stroke-linecap="round"/>',
         f'<path d="M{x2},{y2} l-18,-11 v22 z" fill="{color}"/>']
    if label: s.append(text((x1 + x2) / 2, y1 - 16, label, 15, '#0f172a', 700, 'middle'))
    if sub: s.append(text((x1 + x2) / 2, y1 + 30, sub, 13, '#64748b', 500, 'middle'))
    return s

def gen_system():
    W, H = 2000, 760
    s = frame(W, H, 'Как это работает', 'System overview: TV stream → relay → Wi-Fi → ESP32-S3 → display + speaker')
    y, h = 260, 170
    s += box(60, y, 270, h, 'МЭТР ТВ', ['прямой эфир', 'RTMP / HLS'], '#b01e34')
    s += arrow(330, y + h / 2, 450, y + h / 2, 'RTMP')
    s += box(450, y, 360, h, 'Ретранслятор', ['minitv-relay (Go + ffmpeg)', 'MJPEG 280×158 · ~12 fps', 'MP3 48 kbps mono'], '#0f172a')
    s += arrow(810, y + h / 2, 960, y + h / 2, 'HTTP', sub='/metr.mjpg  /metr.mp3')
    s += box(960, y, 230, h, 'Wi-Fi', ['2.4 GHz', 'LAN или ?key='], '#0369a1')
    s += arrow(1190, y + h / 2, 1320, y + h / 2)
    s += box(1320, y - 40, 300, h + 80, 'ESP32-S3-Zero', ['PSRAM jitter-буфер', 'JPEG → RGB565', 'MP3 → PCM (libhelix)', 'A/V-синхронизация', 'веб-интерфейс minitv.local'], '#111827')
    # outputs
    s += [f'<path d="M1620,{y+40} C1680,{y+40} 1680,{y-30} 1730,{y-30}" fill="none" stroke="#334155" stroke-width="5"/>',
          f'<path d="M1744,{y-30} l-18,-11 v22 z" fill="#334155"/>',
          f'<path d="M1620,{y+h-40} C1680,{y+h-40} 1680,{y+h+70} 1730,{y+h+70}" fill="none" stroke="#334155" stroke-width="5"/>',
          f'<path d="M1744,{y+h+70} l-18,-11 v22 z" fill="#334155"/>']
    s += box(1745, y - 100, 200, 140, 'ST7789', ['SPI 40 MHz', '280×240'], '#1d4ed8')
    s += box(1745, y + h, 200, 140, 'MAX98357A', ['I2S → 3 W', 'динамик 4 Ω'], '#4c1d95')
    s += [text(1680, y - 90, 'SPI', 15, '#0f172a', 700, 'middle'), text(1680, y + h + 120, 'I2S', 15, '#0f172a', 700, 'middle')]
    # feature strip
    feats = ['Задержка ~7 с, видео и звук синхронны', 'Автосброс при рассинхроне или зависании', 'Шум «как в старом ТВ» при обрыве', 'Настройки и Wi-Fi через браузер']
    for i, f in enumerate(feats):
        x = 60 + i * 475
        s += [f'<rect x="{x}" y="590" width="455" height="70" rx="16" fill="#ffffff" stroke="#e2e8f0" stroke-width="2"/>',
              f'<circle cx="{x+34}" cy="625" r="10" fill="#b01e34"/>', text(x + 56, 631, f, 16, '#0f172a', 600)]
    save('system-overview', s)

if __name__ == '__main__':
    gen_display(); gen_amp(); gen_full(); gen_system()
