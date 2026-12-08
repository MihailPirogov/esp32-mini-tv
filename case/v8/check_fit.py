#!/usr/bin/env python3
"""
v8 fit check: the new retro front vs OUR front with the board socket (source/minitv_front_socket_knobs.stl),
vs the v7 retro front (face), and vs the original body (original Megazoid body.stl).
Design coordinates: z = 0 back plane of the front slab, z < 0 socket / board backing, +z face.
Source STL is in print orientation: design z = file z - 4.36.
"""
import os, numpy as np, trimesh, manifold3d as mf
from shapely.geometry import Polygon
from shapely.ops import unary_union
H = os.path.dirname(os.path.abspath(__file__))
DZ = 4.36
def load(p, dz=0.0):
    t = trimesh.load(p); t.apply_translation([0, 0, dz]); return t
src = load(f'{H}/source/minitv_front_socket_knobs.stl', -DZ)
new = load(f'{H}/stl/front_retro_v8_origcoords.stl')
v7 = load(f'{H}/../v7/stl/front_retro_origcoords.stl')
body = load(f'{H}/source/body.stl')
def M(t): return mf.Manifold(mf.Mesh(vert_properties=np.array(t.vertices, np.float32), tri_verts=np.array(t.faces, np.uint32)))
ms, mn, m7, mb = M(src), M(new), M(v7), M(body)
big = mf.Manifold.cube([400, 400, 100])
def slab(z0, z1): return mf.Manifold.cube([400, 400, z1 - z0]).translate([-200, -200, z0])
def polys(m, z):
    s = m.section([0, 0, 1], [0, 0, z]); p = s.to_2D(to_2D=np.eye(4))[0]; return p.polygons_full
def holes(m, z): return [Polygon(i) for g in polys(m, z) for i in g.interiors]
ok = True
def chk(name, cond, extra=''):
    global ok; ok &= bool(cond); print(('PASS ' if cond else 'FAIL ') + name, extra)

print('v8 front (design coords): bounds', new.bounds.round(2).tolist(), ' volume %.1f mm3' % mn.volume(), ' manifold', mn.status(), ' genus', mn.genus(), '(source genus %d)' % ms.genus())

# 1. everything at z <= 1.6 (socket, board backing, slab, back plane, pin pocket, window bevel) identical to OUR front
lo = slab(-50, 1.6)
a, b = ms ^ lo, mn ^ lo
gr = slab(0.99, 1.6) ^ mf.Manifold.cube([6.2, 14.2, 5]).translate([95.7, 52.77, 0])   # original grille recess in the slab
diff_add = b - a; diff_rem = a - b
fill_in_grille = (diff_add ^ gr).volume(); add_elsewhere = (diff_add - gr).volume()
print('\n[1] z <= 1.6 (socket / board backing / slab) vs our front:')
print('    added in v8: %.3f mm3, of which in the original grille recess: %.3f mm3, elsewhere: %.3f mm3' % (diff_add.volume(), fill_in_grille, add_elsewhere))
print('    removed from our front: %.3f mm3' % diff_rem.volume())
chk('socket + board backing + slab unchanged except the grille recess filled (added elsewhere < 0.1 mm3, removed < 0.1 mm3)',
    add_elsewhere < 0.1 and diff_rem.volume() < 0.1)
# socket only (z < 0)
neg = slab(-50, 0)
a, b = ms ^ neg, mn ^ neg
d = (a - b).volume() + (b - a).volume()
chk('socket / board backing (z < 0: walls, PCB shelf, 4 pegs, glue slots, glass pocket) identical', d < 0.01, '(sym. diff %.4f mm3)' % d)

# 2. sections: socket levels
print('\n[2] horizontal sections, symmetric difference of solid area (mm2):')
for z in (-4.3, -3.5, -3.0, -2.5, -2.1, -1.5, -0.5, -0.05, 0.05, 0.5, 0.9, 1.0, 1.3, 1.55, 1.59):
    A = unary_union(polys(src, z)); B = unary_union(polys(new, z))
    print('    z=%5.2f  %8.3f' % (z, A.symmetric_difference(B).area))

# 3. back plane features and outline
ho = sorted(holes(src, .05), key=lambda q: -q.area); hn = sorted(holes(new, .05), key=lambda q: -q.area)
chk('back plane (z=0.05) has window + pin pocket only, as our front', len(hn) == len(ho) == 2, f'({len(hn)} holes)')
chk('window on back plane identical', ho[0].symmetric_difference(hn[0]).area < 0.05)
pko = [h for h in ho if h.bounds[0] < 46][0]; pkn = [h for h in hn if h.bounds[0] < 46][0]
chk('pin pocket identical', pko.symmetric_difference(pkn).area < 0.05)

# 4. face (z > 1.6): retro style
print('\n[3] face z > 1.6:')
up = slab(1.6, 50)
a, b = m7 ^ up, mn ^ up
d = (a - b).volume() + (b - a).volume()
print('    v8 face vs v7 retro face: sym. diff %.3f mm3 (v7 used a shallower window flare, flare 1.45 at z=1.8;' % d)
print('    our front window bevel is steeper, flare 1.87 at z=1.6, so in v8 the flare continues our bevel at 45 deg)')
for z in (1.65, 1.8, 2.0, 2.4, 2.6):
    hs = [h for h in holes(new, z) if h.bounds[0] < 90 and h.area > 500]
    ho_ = [h for h in holes(src, z) if h.bounds[0] < 90 and h.area > 500]
    if hs and ho_:
        print('    z=%.2f visible window: v8 %.2f x %.2f, our front %.2f x %.2f mm' % (z, hs[0].bounds[2]-hs[0].bounds[0], hs[0].bounds[3]-hs[0].bounds[1], ho_[0].bounds[2]-ho_[0].bounds[0], ho_[0].bounds[3]-ho_[0].bounds[1]))

# 5. interference with the body (placement as for the original front: back plane of the slab on the recess floor z=23)
bc = body.bounds.mean(0); oc = src.bounds.mean(0)
sh = [bc[0] - oc[0], bc[1] - oc[1], 23.0 - 0.0]     # design z=0 -> body z=23
print('\n[4] interference with body.stl (front placed at offset', np.round(sh, 3).tolist(), '):')
res = {}
for nm, m in (('our front (socket_knobs)', ms), ('v8 retro front', mn)):
    res[nm] = (mb ^ m.translate(sh)).volume()
    print('    %-26s %.3f mm3' % (nm, res[nm]))
chk('interference with body not worse than our front', res['v8 retro front'] <= res['our front (socket_knobs)'] + 0.05)

# 6. print orientation = source print orientation (socket bottom on the bed): overhangs
pr = load(f'{H}/stl/front_retro_v8.stl'); sp = load(f'{H}/source/minitv_front_socket_knobs.stl')
def down(t):
    n = t.face_normals; c = t.triangles_center
    m = (n[:, 2] < -0.72) & (c[:, 2] > 0.05)
    return t.area_faces[m].sum(), sorted(set(np.round(c[m, 2], 2).tolist()))
for nm, t in (('our front (source)', sp), ('v8', pr)):
    a_, z_ = down(t); print('\n[5] print, socket bottom on the bed: %-18s downward steep area %.1f mm2 at z=%s' % (nm, a_, z_))
print('    (z=6.16 print = 1.8 design: top of the CRT window flare. The front slab overhangs the socket all around exactly as on our front:')
print('     supports "from the bed only", same as the README of our front; alternative there: 2-part dowel variant)')
print('\nALL OK' if ok else '\nSOME CHECKS FAILED')
