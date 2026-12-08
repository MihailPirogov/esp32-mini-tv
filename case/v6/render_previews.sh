#!/bin/bash
# Export STL (print orientation) and PNG previews. Needs OpenSCAD >= 2021.01 (manifold backend is optional, just faster).
OSC=${OSC:-openscad}; BK=${BACKEND:---backend=manifold}
cd "$(dirname "$0")"; mkdir -p stl previews
for p in shell cover antenna_base antenna_rod fit_test; do $OSC $BK -D "part=\"$p\"" -o stl/$p.stl minitv_case_v6.scad; done
pv(){ # name part rotx rotz [extra camera args]
  xvfb-run -a -s "-screen 0 1280x1024x24" $OSC $BK --preview --autocenter --viewall --projection=p --imgsize=1100,900 \
    --camera=0,0,0,$3,0,$4,300 -D "part=\"$2\"" -o previews/$1.png minitv_case_v6.scad
}
pv assembled_front34  assembled 75 30
pv assembled_back34   assembled 75 205
pv exploded           exploded  72 62
pv shell_inside       shell_inside 62 200
pv cover_inside       cover_inside 62 -20
pv section_z          section_z 0 0
pv front_flat         assembled 90 0
pv back_flat          assembled 90 180
pv top_view           assembled 0 0
