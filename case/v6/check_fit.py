#!/usr/bin/env python3
"""Collision check of the printed parts vs. reference component bodies (needs trimesh + manifold3d).
Export reference bodies first:  for p in shell cover display speaker esp amp usbplug; do openscad -D "part=\"m_$p\"" -o /tmp/m/$p.stl minitv_case_v6.scad; done"""
import trimesh, itertools, manifold3d as mf, numpy as np
def L(n):
    t=trimesh.load(f'/tmp/m/{n}.stl'); t.merge_vertices(); return t
names=['shell','cover','display','speaker','esp','amp','usbplug']
def M(t): return mf.Manifold(mf.Mesh(vert_properties=np.array(t.vertices,dtype=np.float32), tri_verts=np.array(t.faces,dtype=np.uint32)))
mm={n:M(L(n)) for n in names}
for a,b in itertools.combinations(names,2):
    v=(mm[a]^mm[b]).volume()
    if v>1e-3: print('overlap',a,b,round(v,2),'mm3', np.round(((mm[a]^mm[b]).bounding_box()),1).tolist())
print('done')
