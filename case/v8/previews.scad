// Preview scenes for v8 (STLs only). Design coords: z=0 back plane of slab, socket at z<0.
// Assembly offset front(design)->body = [-25.3995,-92.898,23].
part = "assembled";
off = [-25.3995, -92.898, 23];
body_c = [0.86,0.74,0.52];  old_c = [0.62,0.50,0.36];  new_c = [0.42,0.24,0.12];
module body(){ color(body_c) import("source/body.stl"); }
module ours(){ color(old_c) translate([0,0,-4.36]) import("source/minitv_front_socket_knobs.stl"); }
module newf(){ color(new_c) import("stl/front_retro_v8_origcoords.stl"); }
if (part=="assembled_new") { body(); translate(off) newf(); }
else if (part=="assembled_ours") { body(); translate(off) ours(); }
else if (part=="front_new") newf();
else if (part=="front_new_back") rotate([180,0,0]) newf();
else if (part=="front_ours_back") rotate([180,0,0]) ours();
else if (part=="front_ours") ours();
else if (part=="side_by_side") { ours(); translate([66,0,0]) newf(); }
else if (part=="side_by_side_back") { rotate([180,0,0]) ours(); translate([66,0,0]) rotate([180,0,0]) newf(); }
else if (part=="exploded") { body(); translate(off+[0,0,22]) newf(); }
