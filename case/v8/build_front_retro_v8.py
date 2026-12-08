#!/usr/bin/env python3
"""
v8: retro-TV face on OUR front with the board socket ("перед с подложкой для платы").
Source: /workspace/minitv-front/minitv_front_socket_knobs.stl (copy in source/), i.e. the original Megazoid front_v2
plus a socket for the 1.69" ST7789 module behind it (z < 0) and the decor (knob + button, button holes closed).
Everything at z <= 1.6 (the socket / board backing with pegs and glue slots, the slab, the back plane, the
pin pocket, the window up to z = 1.6) is kept EXACTLY as in the source. Only the visible face above z = 1.6 is
replaced by the v7 retro face: CRT rounded bezel, control column, two knurled knobs, lamp, grille slots.
Coordinates = original front_v2.stl coordinates (z = 0 = back plane of the front slab, +z = face, z < 0 = socket).
The source STL is stored in PRINT orientation (socket bottom on the bed): design z = file z - 4.36.
Run:  python3 build_front_retro_v8.py      (needs trimesh, shapely, manifold3d, numpy)
"""
import os, json, numpy as np, trimesh, manifold3d as mf
from shapely.geometry import Polygon, box
from shapely.geometry.polygon import orient

HERE = os.path.dirname(os.path.abspath(__file__))
SRC_DZ = 4.36                                  # source STL (print orientation) -> design coordinates
src_tm = trimesh.load(os.path.join(HERE, 'source/minitv_front_socket_knobs.stl'))

# ======================= PARAMETERS (face only, identical to v7) =======================
SLAB_T      = 1.6      # split plane: z <= 1.6 kept from the source, z > 1.6 = new face
WIN_TOP     = 1.8
BEZ_X       = (45.0, 92.6)
BEZ_Y       = (51.1, 85.1)
BEZ_R       = 7.0
BEZ_TOP     = 2.7
BEZ_CH      = 0.45
COL_X       = (94.0, 103.2)
COL_Y       = (51.1, 85.1)
COL_R       = 2.8
COL_TOP     = 2.5
COL_CH      = 0.3
KNOB1       = dict(c=(98.6, 79.4), d=7.4, h=1.0, ribs=24, depth=0.35, skirt=8.0)
KNOB2       = dict(c=(98.6, 71.6), d=5.4, h=0.8, ribs=18, depth=0.30, skirt=6.0)
LAMP        = dict(c=(98.6, 66.8), d=2.6, h=0.5)
GRILLE      = dict(x=(95.6, 101.6), y0=52.9, n=9, pitch=1.4, w=0.7, depth=0.6)
# ========================================================================================

def orient_ccw(p): return orient(p, 1.0)
def cs(poly): return mf.CrossSection([np.array(orient_ccw(poly).exterior.coords)[:-1]])
def ext(poly, z0, z1): return cs(poly).extrude(z1 - z0).translate([0, 0, z0])
def hull2(pa, za, pb, zb):
    pts = [(x, y, za) for x, y in np.array(orient_ccw(pa).exterior.coords)[:-1]] + [(x, y, zb) for x, y in np.array(orient_ccw(pb).exterior.coords)[:-1]]
    return mf.Manifold.hull_points(np.array(pts))
def rrect(x0, x1, y0, y1, r):
    r = min(r, (x1 - x0) / 2 - 0.01, (y1 - y0) / 2 - 0.01)
    return box(x0 + r, y0 + r, x1 - r, y1 - r).buffer(r, resolution=24)
def cyl(x, y, d, z0, z1, d2=None, n=40):
    return mf.Manifold.cylinder(z1 - z0, d / 2, (d2 if d2 is not None else d) / 2, n).translate([x, y, z0])
def knurl(d, h, ribs, depth):
    n = ribs * 8
    pts = [((d / 2 - depth * (0.5 - 0.5 * np.cos(ribs * a))) * np.cos(a), (d / 2 - depth * (0.5 - 0.5 * np.cos(ribs * a))) * np.sin(a))
           for a in (2 * np.pi * i / n for i in range(n))]
    return mf.CrossSection([np.array(pts)]).extrude(h)
def section_polys(mesh, z):
    s = mesh.section([0, 0, 1], [0, 0, z]); p = s.to_2D(to_2D=np.eye(4))[0]
    return p.polygons_full
def to_mf(t): return mf.Manifold(mf.Mesh(vert_properties=np.array(t.vertices, np.float32), tri_verts=np.array(t.faces, np.uint32)))
def to_tm(M):
    m = M.to_mesh(); return trimesh.Trimesh(m.vert_properties[:, :3].astype(np.float64), m.tri_verts, process=False)

src = to_mf(src_tm).translate([0, 0, -SRC_DZ])

# ---------- keep the source up to the slab top (socket + slab + back-side features), unchanged ----------
big = mf.Manifold.cube([400, 400, 100])
lower = src ^ big.translate([-200, -200, -100 + SLAB_T])          # z <= 1.6

# window on the back plane of the source (defines the window cutter, same as v7)
src_d = src_tm.copy(); src_d.apply_translation([0, 0, -SRC_DZ])
g0 = section_polys(src_d, 0.05)[0]
holes = sorted((Polygon(i) for i in g0.interiors), key=lambda q: -q.area)
win0 = holes[0]
assert abs(win0.area - 950.15) < 1, win0.area
# window above the split: the source's own bevel continues up to z = 1.6 (flare 1.867 there), then a 45 deg flare to WIN_TOP
win16 = [Polygon(i) for g in section_polys(src_d, 1.599) for i in g.interiors if Polygon(i).bounds[0] < 90 and Polygon(i).area > 500][0]
flare16 = (win16.bounds[2] - win0.bounds[2])
slope = flare16 / (1.6 - 0.3)
win_top = win16.buffer(slope * (WIN_TOP - 1.6), resolution=24)
cut = hull2(win16, SLAB_T - 0.02, win_top, WIN_TOP) + ext(win_top, WIN_TOP, 10.0)
# the source keeps the original grille recess in the slab (z 1.0..1.6); the new control column sits on it -> fill it
# (as v7 did on the original front). The recess boundary is taken from the source section at z = 1.3.
gp = [Polygon(i) for g in section_polys(src_d, 1.3) for i in g.interiors]
grille_rec = [h for h in gp if h.bounds[0] > 95 and h.bounds[3] < 67.5][0]
grille_fill = ext(grille_rec, 1.0, SLAB_T)

# ---------- CRT bezel (left) ----------  (starts slightly below the split to weld to the slab)
bz = rrect(BEZ_X[0], BEZ_X[1], BEZ_Y[0], BEZ_Y[1], BEZ_R)
bezel = hull2(bz, SLAB_T - 0.02, bz, BEZ_TOP - BEZ_CH) + hull2(bz, BEZ_TOP - BEZ_CH - 0.01, bz.buffer(-BEZ_CH), BEZ_TOP)
# ---------- control column (right) ----------
cp = rrect(COL_X[0], COL_X[1], COL_Y[0], COL_Y[1], COL_R)
column = hull2(cp, SLAB_T - 0.02, cp, COL_TOP - COL_CH) + hull2(cp, COL_TOP - COL_CH - 0.01, cp.buffer(-COL_CH), COL_TOP)

def knob(k):
    x, y = k['c']; z = COL_TOP - 0.01
    skirt = cyl(x, y, k['skirt'], z, COL_TOP + 0.35, k['skirt'] - 0.8)
    body = knurl(k['d'], k['h'] - 0.4, k['ribs'], k['depth']).translate([x, y, z])
    top = cyl(x, y, k['d'] - 2 * k['depth'], COL_TOP + k['h'] - 0.4 - 0.01, COL_TOP + k['h'], k['d'] - 2 * k['depth'] - 0.9)
    m = skirt + body + top
    m = m - mf.Manifold.cube([0.55, k['d'] / 2 - 0.9 + 0.5, 0.5]).translate([x - 0.275, y + 0.9, COL_TOP + k['h'] - 0.4])
    return m
lamp = cyl(*LAMP['c'], LAMP['d'] + 0.8, COL_TOP - 0.01, COL_TOP + 0.2) + cyl(*LAMP['c'], LAMP['d'], COL_TOP + 0.19, COL_TOP + LAMP['h'], LAMP['d'] - 1.2)
slots = None
for i in range(GRILLE['n']):
    yy = GRILLE['y0'] + i * GRILLE['pitch']
    s = mf.Manifold.cube([GRILLE['x'][1] - GRILLE['x'][0], GRILLE['w'], 2.0]).translate([GRILLE['x'][0], yy, COL_TOP - GRILLE['depth']])
    slots = s if slots is None else slots + s

front = lower + grille_fill + bezel + column + knob(KNOB1) + knob(KNOB2) + lamp
front = front - cut - slots
front = mf.Manifold.compose([p for p in front.decompose() if p.volume() > 1.0])

t = to_tm(front)
print('status', front.status(), 'genus', front.genus(), 'watertight', t.is_watertight, 'euler', t.euler_number)
os.makedirs(os.path.join(HERE, 'stl'), exist_ok=True)
t.export(os.path.join(HERE, 'stl/front_retro_v8_origcoords.stl'))
# print orientation = like the source: socket bottom on the bed
tp = t.copy(); tp.apply_translation([-tp.bounds[0][0], -tp.bounds[0][1], -tp.bounds[0][2]])
tp.export(os.path.join(HERE, 'stl/front_retro_v8.stl'))
info = dict(design_bounds=t.bounds.round(3).tolist(), extents=t.extents.round(2).tolist(), volume_mm3=round(float(t.volume), 1),
            source='source/minitv_front_socket_knobs.stl', src_dz=SRC_DZ)
json.dump(info, open(os.path.join(HERE, 'build_info.json'), 'w'), indent=1)
print(json.dumps(info))
