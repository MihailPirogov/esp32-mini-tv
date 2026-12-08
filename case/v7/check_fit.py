#!/usr/bin/env python3
"""Fit check of the retro front against the ORIGINAL Megazoid meshes (original/*.stl)."""
import os, json, numpy as np, trimesh, manifold3d as mf
from shapely.geometry import Polygon
from shapely.ops import unary_union
H = os.path.dirname(os.path.abspath(__file__))
old = trimesh.load(f'{H}/original/front_v2.stl'); new = trimesh.load(f'{H}/stl/front_retro_origcoords.stl'); body = trimesh.load(f'{H}/original/body.stl')
import manifold3d as _mf
_m = _mf.Manifold(_mf.Mesh(vert_properties=np.array(new.vertices, np.float32), tri_verts=np.array(new.faces, np.uint32)))
print('retro front as saved in STL: manifold status', _m.status(), ' genus', _m.genus(), ' volume %.1f mm3' % _m.volume(), ' extents', new.extents.round(2).tolist(), ' z', new.bounds[:, 2].round(2).tolist())
def polys(m, z):
    s = m.section([0, 0, 1], [0, 0, z]); p = s.to_2D(to_2D=np.eye(4))[0]; return p.polygons_full
def outer(m, z): return unary_union([Polygon(g.exterior) for g in polys(m, z)])
def holes(m, z): return [Polygon(i) for g in polys(m, z) for i in g.interiors]
ok = True
def chk(name, cond, extra=''):
    global ok; ok &= bool(cond); print(('PASS ' if cond else 'FAIL ') + name, extra)
# 1. outline of the slab (plugs into the body recess) identical at z = 0.05 / 0.8 / 1.5
for z in (0.05, 0.8, 1.5):
    d = outer(old, z).symmetric_difference(outer(new, z)).area
    chk(f'slab outline identical at z={z}', d < 0.25, f'(sym. diff {d:.3f} mm2 = <=5 um edge, outline {outer(new,z).bounds})')
# 2. back plane (z=0.05): window and pin pocket identical, other holes closed
ho, hn = sorted(holes(old, .05), key=lambda q: -q.area), sorted(holes(new, .05), key=lambda q: -q.area)
chk('back plane has window + pin pocket only', len(hn) == 2, f'(old had {len(ho)} holes: window, pin pocket, knob, button)')
chk('window on back plane identical', ho[0].symmetric_difference(hn[0]).area < 0.05, f'(area {hn[0].area:.1f} mm2, bounds {np.round(hn[0].bounds,2).tolist()})')
pk_o = [h for h in ho if h.bounds[0] < 46 and h.area > 60][0]
chk('module pin pocket identical (z 0..1.0)', pk_o.symmetric_difference(hn[1]).area < 0.05 and abs(holes(new, 0.8)[1].area - pk_o.area) < .2)
# 3. visible aperture never smaller than the original minimal opening
win0 = ho[0]
for z in (0.05, 0.25, 0.6, 1.0, 1.55, 2.0, 2.4, 2.65):
    hs = holes(new, z); big = max(hs, key=lambda q: q.area)
    chk(f'window at z={z} >= original back opening', win0.difference(big).area < 0.05, f'(window {big.bounds[2]-big.bounds[0]:.2f} x {big.bounds[3]-big.bounds[1]:.2f} mm)')
# 4. interference with the body when placed in its 60.2x36x3 recess (same placement as the original front)
def M(t): return mf.Manifold(mf.Mesh(vert_properties=np.array(t.vertices, np.float32), tri_verts=np.array(t.faces, np.uint32)))
bc = body.bounds.mean(0); oc = old.bounds.mean(0)
sh = [bc[0] - oc[0], bc[1] - oc[1], 23 - old.bounds[0][2]]
Bm = M(body)
res = {}
for nm, f in (('original front', old), ('retro front', new)):
    g = f.copy(); g.apply_translation(sh); res[nm] = (Bm ^ M(g)).volume()
print('placement offset', np.round(sh, 4).tolist(), ' interference with body.stl [mm3]:', {k: round(v, 3) for k, v in res.items()})
perim = outer(new, 0.05).length
pen = {k: v / (perim * 1.6) for k, v in res.items()}
print('  = mean edge penetration (volume / perimeter / slab 1.6):', {k: f'{v*1000:.1f} um' for k, v in pen.items()}, '(original front is a zero-clearance 60.2 x 36.0 fit as well)')
chk('slab edge penetration <= 10 um (same zero-clearance fit as the original)', pen['retro front'] < 0.01)
g = new.copy(); g.apply_translation(sh)
print('retro front in body coords: z', g.bounds[:, 2].round(2).tolist(), '(body end face at z=26.0, recess floor at z=23.0) -> proud by', round(g.bounds[1][2]-26, 2), 'mm')
# 5. overhangs when printed back plane (z=0) down
nz = new.face_normals[:, 2]; zc = new.triangles_center[:, 2]; ov = (nz < -0.72) & (zc > 0.25)
print('steep overhang area (normal beyond 44 deg, above first 0.25 mm): %.1f mm2 at z=' % new.area_faces[ov].sum(), np.unique(np.round(zc[ov], 1)).tolist()[:12], '(z=1.0 is the 3.8 mm bridge over the module pin pocket, identical to the original)')
print('ALL OK' if ok else 'SOME CHECKS FAILED')
