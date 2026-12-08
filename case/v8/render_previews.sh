#!/bin/bash
# PNG previews via OpenSCAD (needs xvfb-run). OSC=path to openscad
OSC=${OSC:-openscad}; cd "$(dirname "$0")"; mkdir -p previews
pv(){ # name part rx rz [dist] [imgsize]
  xvfb-run -a -s "-screen 0 1280x1024x24" $OSC --backend=manifold --preview --autocenter --viewall --projection=p --imgsize=${6:-1100,900} \
    --camera=0,0,0,$3,0,$4,${5:-300} -D "part=\"$2\"" -o previews/$1.png previews.scad
}
pv assembled_new_34     assembled_new    38 -28
pv assembled_ours_34    assembled_ours   38 -28
pv front_flat           front_new         0 0
pv front_34             front_new        35 -25
pv front_inside         front_new_back   35 30
pv front_inside_ours    front_ours_back  35 30
pv exploded             exploded         50 -30
pv side_by_side_flat    side_by_side      0 0 300 1400,700
pv side_by_side_34      side_by_side     42 -22 300 1400,800
pv side_by_side_inside  side_by_side_back 40 25 300 1400,800
