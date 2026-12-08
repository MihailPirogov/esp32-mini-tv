// Preview scenes for the retro front (STLs only; not a model). Assembly offset front->body (original coords) = [-25.3995,-92.898,23].
part = "assembled";
off = [-25.3995, -92.898, 23];
body_c = [0.86,0.74,0.52];  old_c = [0.55,0.57,0.62];  new_c = [0.42,0.24,0.12];
module body(){ color(body_c) import("original/body.stl"); }
module oldf(){ color(old_c) import("original/front_v2.stl"); }
module newf(){ color(new_c) import("stl/front_retro_origcoords.stl"); }
if (part=="assembled_new") { body(); translate(off) newf(); }
else if (part=="assembled_old") { body(); translate(off) oldf(); }
else if (part=="front_new") newf();
else if (part=="front_old") oldf();
else if (part=="front_back") rotate([180,0,0]) newf();
else if (part=="front_back_old") rotate([180,0,0]) oldf();
else if (part=="side_by_side") { oldf(); translate([66,0,0]) newf(); }
else if (part=="exploded") { body(); translate(off+[0,0,22]) newf(); }
