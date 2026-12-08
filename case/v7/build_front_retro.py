#!/usr/bin/env python3
"""
Retro-TV front panel for the ORIGINAL Megazoid Mini-ESP32-TV body (github.com/Megazoids-Hut/Mini-ESP32-TV, Unlicense).
Only the FACE of front_v2.stl is redesigned; everything that touches the body / module stays identical:
  * outer outline 60.2 x 36.0 mm (plugs into the 60.2 x 36.0 x 3.0 recess at the open end of body.stl), z = 0..1.6 slab
  * flat back plane z = 0, window opening on the back plane (33.68 x 29.0, r~5.6) at the same place,
  * module pin pocket on the back (z 0..1.0).
Face (z > 1.6) is new: CRT-style rounded bezel, control column with two knurled knobs, lamp, speaker-grille slots.
Coordinates = original front_v2.stl coordinates (z = 0 back plane, +z = face).
Print: back plane (z=0) on the bed, no supports (all face features grow upward, overhangs <= 45 deg).
Run:  python3 build_front_retro.py        (needs trimesh, shapely, manifold3d, numpy)
"""
import os, json, numpy as np, trimesh, manifold3d as mf
from shapely.geometry import Polygon, box
from shapely.geometry.polygon import orient

HERE = os.path.dirname(os.path.abspath(__file__))
orig = trimesh.load(os.path.join(HERE, 'original/front_v2.stl'))

# ======================= PARAMETERS (face only) =======================
SLAB_T      = 1.6      # slab thickness of the original (back interface: DO NOT CHANGE)
WIN_BEVEL   = 1.45     # window flare reached at z = WIN_TOP (orig: ~1.2 at z 1.5, ~1.4 at z 1.7)
WIN_TOP     = 1.8
BEZ_X       = (45.0, 92.6)     # CRT bezel panel (left), x range
BEZ_Y       = (51.1, 85.1)
BEZ_R       = 7.0              # big CRT-like outer corner radius
BEZ_TOP     = 2.7              # bezel top z (orig frame: 2.0; recess depth in body = 3.0)
BEZ_CH      = 0.45             # outer top-edge chamfer
COL_X       = (94.0, 103.2)    # control column (right)
COL_Y       = (51.1, 85.1)
COL_R       = 2.8
COL_TOP     = 2.5
COL_CH      = 0.3
KNOB1       = dict(c=(98.6, 79.4), d=7.4, h=1.0, ribs=24, depth=0.35, skirt=8.0)   # big knob
KNOB2       = dict(c=(98.6, 71.6), d=5.4, h=0.8, ribs=18, depth=0.30, skirt=6.0)   # small knob
LAMP        = dict(c=(98.6, 66.8), d=2.6, h=0.5)
GRILLE      = dict(x=(95.6, 101.6), y0=52.9, n=9, pitch=1.4, w=0.7, depth=0.6)
OUTLINE_SHRINK = 0.0   # mm per side; 0 = exactly the original 60.2 x 36.0 (zero clearance in the body recess). Use 0.05..0.1 if your prints come out tight.
# ======================================================================

def orient_ccw(p): return orient(p, 1.0)
def cs(poly): return mf.CrossSection([np.array(orient_ccw(poly).exterior.coords)[:-1]])
def ext(poly, z0, z1): return cs(poly).extrude(z1 - z0).translate([0, 0, z0])
def hull2(pa, za, pb, zb, e=None):
    """exact loft between two convex polygons (hull of their vertices, no sliver slabs)"""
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

# ---------- interface taken from the original mesh ----------
g0 = section_polys(orig, 0.05)[0]
outer = Polygon(g0.exterior)
if OUTLINE_SHRINK: outer = outer.buffer(-OUTLINE_SHRINK, join_style=2)
holes = sorted((Polygon(i) for i in g0.interiors), key=lambda q: -q.area)
win0 = holes[0]                                                    # the screen window on the back plane
pocket = [h for h in holes if h.bounds[0] < 46 and h.area > 60][0]  # pin pocket (x 45..48.84)
assert abs(win0.area - 950.15) < 1, win0.area

# ---------- slab (identical back side) ----------
base = ext(outer, 0, SLAB_T)
base = base - ext(pocket, -0.1, 1.0)                                # module pin pocket, as in the original
# window: straight 0..0.3 (orig), bevel to +WIN_BEVEL at z=WIN_TOP (crosses the slab face at 1.6), straight above
win1 = win0.buffer(WIN_BEVEL, resolution=24)
cut = ext(win0, -0.1, 0.3) + hull2(win0, 0.3, win1, WIN_TOP) + ext(win1, WIN_TOP, 4.0)
# original knob/button through-holes and grille recess are simply closed (the new face carries fake knobs)

# ---------- CRT bezel (left) ----------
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
    m = m - mf.Manifold.cube([0.55, k['d'] / 2 - 0.9 + 0.5, 0.5]).translate([x - 0.275, y + 0.9, COL_TOP + k['h'] - 0.4])   # pointer notch
    return m
lamp = cyl(*LAMP['c'], LAMP['d'] + 0.8, COL_TOP - 0.01, COL_TOP + 0.2) + cyl(*LAMP['c'], LAMP['d'], COL_TOP + 0.19, COL_TOP + LAMP['h'], LAMP['d'] - 1.2)
slots = None
for i in range(GRILLE['n']):
    yy = GRILLE['y0'] + i * GRILLE['pitch']
    s = mf.Manifold.cube([GRILLE['x'][1] - GRILLE['x'][0], GRILLE['w'], 2.0]).translate([GRILLE['x'][0], yy, COL_TOP - GRILLE['depth']])
    slots = s if slots is None else slots + s

front = base + bezel + column + knob(KNOB1) + knob(KNOB2) + lamp
front = front - cut - slots
# drop zero-volume slivers left by coincident-surface booleans (keep real bodies only)
front = mf.Manifold.compose([p for p in front.decompose() if p.volume() > 1.0])

def to_tm(M):
    m = M.to_mesh(); return trimesh.Trimesh(m.vert_properties[:, :3].astype(np.float64), m.tri_verts, process=False)
t = to_tm(front)
print('status',front.status(),'genus',front.genus(),'watertight',t.is_watertight,'euler',t.euler_number)
assert t.is_watertight
# export in ORIGINAL coordinates (for fit checks) and shifted to the origin (for the slicer)
os.makedirs(os.path.join(HERE, 'stl'), exist_ok=True)
t.export(os.path.join(HERE, 'stl/front_retro_origcoords.stl'))
ts = t.copy(); ts.apply_translation([-ts.bounds[0][0], -ts.bounds[0][1], 0])
ts.export(os.path.join(HERE, 'stl/front_retro.stl'))
info = dict(bounds=t.bounds.round(3).tolist(), extents=t.extents.round(2).tolist(), volume_mm3=round(float(t.volume), 1),
            watertight=bool(t.is_watertight), faces=int(len(t.faces)))
json.dump(info, open(os.path.join(HERE, 'build_info.json'), 'w'), indent=1)
print(json.dumps(info))
if os.environ.get('DEBUG'):
    for nm, M in (('base', base), ('base-cut', base - cut), ('bezel', bezel), ('column', column), ('knob1', knob(KNOB1)), ('knob2', knob(KNOB2)), ('lamp', lamp), ('slots', slots), ('front', front)):
        print(nm, 'genus', M.genus(), 'vol', round(M.volume(), 1), 'parts', len(M.decompose()))
if os.environ.get('DEBUG'):
    for p in front.decompose(): print('piece vol', round(p.volume(), 2), np.round(p.bounding_box(), 2).tolist())
