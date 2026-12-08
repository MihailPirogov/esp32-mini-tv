// ============================================================================
// Mini-TV (ESP32-S3-Zero + ST7789 1.69" 240x280 + MAX98357A + YDSB-2828) — retro case v6
// Parametric OpenSCAD. Units: mm.  Two printed parts: FRONT SHELL + BACK COVER (+ optional antenna).
//
// Model frame (assembled): X → right, Y → depth (front face y=0, back = +Y), Z ↑ up.
// Select what to render/export with:  openscad -D 'part="shell"' ...
//   parts: shell | cover | antenna_base | antenna_rod | fit_test | assembled | exploded | shell_inside | cover_inside | section_z
// shell/cover/antenna/fit_test are exported already ROTATED INTO PRINT ORIENTATION.
// Legend  [V] = dimension verified from datasheet/vendor drawing,  [A] = assumed/needs a caliper check.
// ============================================================================
part = "assembled";
$fn = 48;

// ---------------- general ----------------
wall   = 2.0;     // side wall
plate  = 2.4;     // front plate thickness
tol    = 0.3;     // fit clearance per side for pockets
R      = 4.0;     // outer corner radius
ch     = 1.0;     // front edge chamfer

// ---------------- components ----------------
// ST7789 1.69" IPS module, lcdwiki MSP1691 drawing  [V]
pcb_l = 48.0;  pcb_w = 31.0;  pcb_t = 1.6;     // PCB (long axis horizontal, pin edge on the LEFT)
lcm_l = 37.43; lcm_w = 30.07; lcm_t = 1.56;    // glass+backlight [V]
tape_t = 0.30;                                  // adhesive tape LCM->PCB [V]
aa_l = 32.634; aa_w = 27.972;                   // active area [V]
aa_u = 6.39;                                    // pin edge -> AA start [V]
hole_u = [2.51, 45.50]; hole_v = [2.50, 28.50]; // 4 mounting holes [V], diameter ~2.2 [A]
smd_t  = 1.10;                                  // SMD height on PCB back [V]
pin_back = 8.38;                                // pin length behind PCB (cut/bend, or solder wires) [V]
// Waveshare ESP32-S3-Zero  [V: 23.5 x 18 mm; thickness/USB height A]
esp_l = 23.5; esp_w = 18.0; esp_t = 1.0;  esp_top = 3.6;  // PCB thickness [A], tallest part (USB-C shell) above PCB [A]
usb_h = 3.26; usb_cw = 9.4;                      // USB-C receptacle [A]
// MAX98357A breakout — Adafruit 3006: 19.4 x 17.8 x 3.0 [V]  (terminal block / header taller [A]); clones ~17-19 mm [A]
amp_l = 19.4;  amp_w = 17.8;  amp_t = 1.0; amp_top = 6.0;
// YDSB-2828 box speaker: 28 x 28 x 13 (Ozon listing) [V]; other 2828 variants are 10-11.5 mm thick [A]
spk = 28.0;  spk_t = 13.0;

// ---------------- layout ----------------
pocket_pcb_h = 4.0;                      // height of the PCB locating walls on the plate
glass_stack  = lcm_t + tape_t + 0.04;    // plate -> PCB front surface (bosses)
part_gap = 1.6;                          // partition wall display | speaker
zc = 22.8;                               // screen/speaker centre height

// X layout of the front (left→right): wall | display pocket | partition | speaker pocket | wall
pk_x0 = wall;                            // display pocket left edge
pk_w  = pcb_l + 2*tol;                   // 48.6
pk_x1 = pk_x0 + pk_w;
sp_x0 = pk_x1 + part_gap;                // speaker pocket
sp_w  = spk + 2*0.2;                     // 28.4
sp_x1 = sp_x0 + sp_w;
W = sp_x1 + wall;                        // overall width  (≈ 82.6)
H = 44;                                  // overall height
pcb_x0 = pk_x0 + tol;                    // PCB left edge (pin edge)
pcb_z0 = zc - pcb_w/2;                   // PCB bottom edge
aa_cx  = pcb_x0 + aa_u + aa_l/2;         // active-area centre (x)
spk_cx = sp_x0 + sp_w/2;

Di = 15.2;                               // interior depth behind the plate
Ds = plate + Di;                         // shell depth (without bezel) = 17.6
fl_t = 2.0;                              // cover flange thickness
hump_d = 12.0;                           // cover "CRT hump" depth behind the flange
hump_wall = 2.0;

// ---------------- screws (M2 self-tapping into plastic; or heat-set insert: boss_pilot = 3.2) -------------
boss_d = 4.6; boss_pilot = 1.8; boss_len = 7.0; scr_in = 4.0;
bosses = [[scr_in,scr_in],[W-scr_in,scr_in],[scr_in,H-scr_in],[W-scr_in,H-scr_in]];

// ---------------- front face decor ----------------
win_w = aa_l + 0.7;  win_h = aa_w + 0.7;  win_r = 4.0;   // window ≈ active area + 0.35/side
bez_taper = 0.9;  bez_depth = 1.0;                       // 45°-ish bevel around the window (plate front is FLAT → prints face-down without supports)
bez_gap = 2.2; bez_gw = 0.6; groove_d = 0.5;            // engraved CRT-frame line around the window
grille_d = 22; grille_hole = 1.8; grille_pitch = 3.0;    // speaker grille (sound port position on the speaker [A])
knob_d = 6.0; knob_pos = [[59,3.7],[72,3.7]];
foot_h = 1.5;

// ---------------- hump layout (cover) ----------------
hump_m = 8.5;                                         // hump inset from the case outline (corner zones stay free for screws; flange overhang ≤ 8.5 → prints without supports)
hx0 = hump_m;                                         // hump left edge (USB-C exits through this wall)
esp_pk = [esp_l+2*0.2, esp_w+2*0.3];                  // ESP niche (inside corner brackets)
amp_pk = [amp_l+2*0.3, amp_w+2*0.3];                  // amp niche
hump_w = W - 2*hump_m;                                // hump outer width  (65.6)
hint_w = hump_w - 2*hump_wall;                        // hump interior width
niche_h = max(esp_pk[1], amp_pk[1]) + 2.0;            // height needed by the niches
hump_h = 27.2;                                        // hump outer height
hint_h = hump_h - 2*hump_wall;                        // hump interior height (23.2)
hz0 = zc - hump_h/2;
pad = 0.8;                                            // board stand-off pads (clear bottom-side SMD parts)
usb_slot = [13.5, 7.0];                               // cable plug cut-out (z, y)

// ---------------- helpers ----------------
module rr(w,h,r){ translate([r,r]) offset(r=r) square([w-2*r,h-2*r]); }       // rounded rect, origin at corner
module ext(y0,y1){ translate([0,y1,0]) rotate([90,0,0]) linear_extrude(y1-y0) children(); } // 2D(x,z) → solid y0..y1
module cyl_y(x,z,d,y0,y1,fn=48){ translate([x,y1,z]) rotate([90,0,0]) cylinder(d=d,h=y1-y0,$fn=fn); }
module box(x0,x1,y0,y1,z0,z1){ translate([x0,y0,z0]) cube([x1-x0,y1-y0,z1-z0]); }
module rrbox(cx,cz,w,h,r,y0,y1){ ext(y0,y1) translate([cx-w/2,cz-h/2]) rr(w,h,r); }

// ============================================================================
// FRONT SHELL
// ============================================================================
module hexgrille(){   // holes through plate
  for(i=[-5:5], j=[-5:5]){
    x = spk_cx + i*grille_pitch + (abs(j)%2)*grille_pitch/2;
    z = zc + j*grille_pitch*0.866;
    if (norm([x-spk_cx, z-zc]) <= grille_d/2 - grille_hole/2)
      cyl_y(x,z,grille_hole,-1,plate+1,16);
  }
}
module shell(){
  difference(){
    union(){
      // outer body, chamfered front edge
      hull(){
        ext(ch,Ds) rr(W,H,R);
        ext(0,ch) translate([ch,ch]) rr(W-2*ch,H-2*ch,R-ch);
      }
      // feet
      for(x=[8,W-20]) box(x,x+12,3,Ds-3,-foot_h,0.01);
    }
    // hollow interior
    ext(plate,Ds+1) translate([wall,wall]) rr(W-2*wall,H-2*wall,R-wall);
    // screen window with bevel on the front side
    hull(){
      ext(bez_depth,bez_depth+0.01) translate([aa_cx-win_w/2, zc-win_h/2]) rr(win_w,win_h,win_r);
      ext(-0.01,0)                  translate([aa_cx-win_w/2-bez_taper, zc-win_h/2-bez_taper]) rr(win_w+2*bez_taper,win_h+2*bez_taper,win_r+bez_taper);
    }
    ext(bez_depth,plate+0.01) translate([aa_cx-win_w/2, zc-win_h/2]) rr(win_w,win_h,win_r);
    // engraved frame line
    ext(-0.01,groove_d) difference(){
      translate([aa_cx-win_w/2-bez_gap-bez_gw, zc-win_h/2-bez_gap-bez_gw]) rr(win_w+2*(bez_gap+bez_gw), win_h+2*(bez_gap+bez_gw), win_r+bez_gap+bez_gw);
      translate([aa_cx-win_w/2-bez_gap, zc-win_h/2-bez_gap]) rr(win_w+2*bez_gap, win_h+2*bez_gap, win_r+bez_gap);
    }
    hexgrille();
    // engraved "knobs": ring + slot
    for(k=knob_pos){
      ext(-0.01,groove_d) difference(){ translate([k[0],k[1]]) circle(d=knob_d); translate([k[0],k[1]]) circle(d=knob_d-1.2); }
      ext(-0.01,groove_d) translate([k[0]-knob_d/2+0.6,k[1]-0.3]) square([knob_d-1.2,0.6]);
    }
  }
  // ---- display niche: PCB locating walls + glass standoffs + pegs (all on the inside of the plate)
  difference(){
    union(){
      // frame around PCB (walls 1.2)
      difference(){
        box(pk_x0, pk_x1, plate-0.01, plate+pocket_pcb_h, pcb_z0-tol-1.2, pcb_z0+pcb_w+tol+1.2);
        box(pk_x0-1, pk_x1+1, plate-1, plate+pocket_pcb_h+1, pcb_z0-tol, pcb_z0+pcb_w+tol);
      }
      // partition display | speaker (with wire notch at its rear edge)
      difference(){
        box(pk_x1-0.01, sp_x1-sp_w, plate-0.01, plate+spk_t+0.4, pcb_z0-tol-1.2, pcb_z0+pcb_w+tol+1.2);
        box(pk_x1-1, sp_x1-sp_w+1, plate+8, plate+spk_t+1, zc-4, zc+4);   // wire notch
      }
      // standoffs under PCB mounting-hole areas (glass-free strips) + pegs through the holes
      for(u=hole_u, v=hole_v){
        cyl_y(pcb_x0+u, pcb_z0+v, 4.0, plate-0.01, plate+glass_stack);
        cyl_y(pcb_x0+u, pcb_z0+v, 1.7, plate, plate+glass_stack+pcb_t-0.1, 24);
      }
    }
  }
  // ---- speaker niche: walls (bottom/top; side = shell wall), speaker sits on the plate behind the grille
  difference(){
    union(){
      box(sp_x0, sp_x1, plate-0.01, plate+spk_t+0.4, zc-spk/2-0.2-1.2, zc-spk/2-0.2);
      box(sp_x0, sp_x1, plate-0.01, plate+spk_t+0.4, zc+spk/2+0.2, zc+spk/2+0.2+1.2);
    }
  }
  // ---- cover screw bosses at the rear corners; 45° ramp under each boss so it prints without supports
  difference(){
    union(){
      for(b=bosses) hull(){
        cyl_y(b[0],b[1],boss_d,Ds-boss_len,Ds);
        cyl_y(b[0]<W/2? wall+0.3 : W-wall-0.3, b[1]<H/2? wall+0.3 : H-wall-0.3, 0.6, Ds-boss_len-4.6, Ds-boss_len-4.0, 12);
        cyl_y(b[0]<W/2? wall+0.3 : W-wall-0.3, b[1]<H/2? wall+0.3 : H-wall-0.3, 0.6, Ds-boss_len, Ds, 12);
      }
    }
    for(b=bosses) cyl_y(b[0],b[1],boss_pilot,Ds-boss_len+0.8,Ds+1,24);
  }
}

// ============================================================================
// BACK COVER  (model frame; flange front face at y = Ds)
// ============================================================================
module cover(){
  yf = Ds;                         // flange front face
  yb = Ds+fl_t;                    // flange back face
  yr = yb+hump_d;                  // rear face of hump
  yfloor = yr-hump_wall;           // inside floor of the hump
  difference(){
    union(){
      // flange (same outline as the shell)
      ext(yf,yb) rr(W,H,R);
      // plug lips: 4 segments between the bosses, 0.25 clearance to the shell inside
      lt=1.2; lc=0.25; ld=1.6; s0=10;
      box(s0, W-s0, yf-ld, yf+0.01, H-wall-lc-lt, H-wall-lc);
      box(s0, W-s0, yf-ld, yf+0.01, wall+lc, wall+lc+lt);
      box(wall+lc, wall+lc+lt, yf-ld, yf+0.01, s0, H-s0);
      box(W-wall-lc-lt, W-wall-lc, yf-ld, yf+0.01, s0, H-s0);
      // display pushers (hold the PCB against the standoffs): ø3.4 columns at the 4 PCB holes
      for(u=hole_u, v=hole_v) cyl_y(pcb_x0+u, pcb_z0+v, 3.2, plate+glass_stack+pcb_t+0.05, yf+0.01);
      // speaker pushers: 4 pads
      for(x=[62, 72.4], z=[zc-spk/2+3, zc+spk/2-7])
        box(x,x+4,yf-(Ds-(plate+spk_t+0.05)),yf+0.01,z,z+4);
      // CRT hump (hollow, rear edge chamfered)
      hull(){
        ext(yb-0.01, yr-1.6) translate([hx0, hz0]) rr(hump_w,hump_h,3);
        ext(yr-0.01, yr)     translate([hx0+1.6, hz0+1.6]) rr(hump_w-3.2,hump_h-3.2,2);
      }
    }
    // flange opening over the niche area (cables / boards come through); the rest of the flange keeps the pusher bases
    ext(yf-3, yr-hump_wall) translate([hx0+hump_wall+0.0, zc-niche_h/2]) rr(0.4+esp_pk[0]+3.0+amp_pk[0]+0.8, niche_h, 2);
    ext(yb-0.01, yr-hump_wall) translate([hx0+hump_wall, hz0+hump_wall]) rr(hint_w, hint_h, 2);   // hollow hump
    // countersunk M2 screw holes
    for(b=bosses){
      cyl_y(b[0],b[1],2.4,yf-1,yb+1,24);
      translate([b[0],yb+0.01,b[1]]) rotate([90,0,0]) cylinder(d1=4.4,d2=2.4,h=1.3,$fn=24);
    }
    // USB-C cable slot, in the LEFT hump wall, centred on the receptacle height
    ycen = yfloor - pad - esp_t - usb_h/2;
    uy1 = min(ycen+usb_slot[1]/2, yfloor);  uy0 = uy1 - usb_slot[1];
    hull(){
      translate([hx0-1, uy0+2, zc - usb_slot[0]/2+2]) cube([hump_wall+2, usb_slot[1]-4, usb_slot[0]-4]);
      translate([hx0-1, uy0, zc - usb_slot[0]/2+0.1]) cube([hump_wall+2, usb_slot[1], usb_slot[0]-0.2]);
    }
    // ventilation slots in hump top / bottom walls (over ESP)
    for(i=[0:9]) {
      box(hx0+hump_wall+4+i*3.6, hx0+hump_wall+4+i*3.6+1.6, yb+2.5, yr-hump_wall-1.5, hz0+hump_h-hump_wall-0.5, hz0+hump_h+1);
    }
    // speaker wires pass-through between hump and speaker pocket is via the open flange (nothing to cut)
  }
  // ---- ESP niche (left) and amp niche (right) on the hump floor
  esp_x0 = hx0+hump_wall+0.4;
  amp_x0 = esp_x0 + esp_pk[0] + 3.0;
  difference(){
    union(){
      // stand-off pads
      for(sx=[0,1], sz=[0,1]) box(esp_x0+1+sx*(esp_pk[0]-6), esp_x0+5+sx*(esp_pk[0]-6), yfloor-pad, yfloor+0.01,
                                  zc-esp_pk[1]/2+1+sz*(esp_pk[1]-6), zc-esp_pk[1]/2+5+sz*(esp_pk[1]-6));
      for(sx=[0,1], sz=[0,1]) box(amp_x0+1+sx*(amp_pk[0]-6), amp_x0+5+sx*(amp_pk[0]-6), yfloor-pad, yfloor+0.01,
                                  zc-amp_pk[1]/2+1+sz*(amp_pk[1]-6), zc-amp_pk[1]/2+5+sz*(amp_pk[1]-6));
    }
  }
  corner_blocks(esp_x0, zc-esp_pk[1]/2, esp_pk[0], esp_pk[1], yfloor, esp_t);
  corner_blocks(amp_x0, zc-amp_pk[1]/2, amp_pk[0], amp_pk[1], yfloor, amp_t, [0,1]);  // lips only on the right: keeps the terminal block edge free
}
// simple corner stops (4×4 blocks) with a small retaining lip toward the board
module corner_blocks(x0,z0,w,h,floor_y,bt,lips=[1,1]){
  hh = pad+bt+0.6;
  for(sx=[0,1], sz=[0,1]){
    bx = sx? x0+w : x0-1.4;   bz = sz? z0+h : z0-1.4;
    box(bx, bx+1.4, floor_y-hh, floor_y+0.01, bz-(sz?0:3.2)+(sz?0:0), bz+1.4+(sz?3.2:0));   // Z-leg
    box(sx? x0+w-3.2 : x0-1.4, sx? x0+w+1.4 : x0+3.2, floor_y-hh, floor_y+0.01, sz? z0+h : z0-1.4, sz? z0+h+1.4 : z0);  // X-leg
    // lip over the board edge
    if(lips[sx]) box(sx? x0+w-0.9 : x0, sx? x0+w : x0+0.9, floor_y-hh, floor_y-hh+0.6, sz? z0+h-3 : z0, sz? z0+h : z0+3);
  }
}

// ============================================================================
// ANTENNA (optional): base glued on the roof, two rods Ø2 press-fit (or use Ø2 steel wire)
// ============================================================================
module antenna_base(){
  difference(){
    union(){ cylinder(d=12,h=2); translate([0,0,2]) scale([1,1,0.55]) sphere(d=8); }
    for(s=[-1,1]) translate([s*0.2,0,2.6]) rotate([0,s*35,0]) translate([0,0,-0.5]) cylinder(d=2.15,h=6,$fn=24);
  }
}
module antenna_rod(){ union(){ cylinder(d=2,h=45,$fn=24); translate([0,0,45]) sphere(d=3.4,$fn=24); } }

// ============================================================================
// REFERENCE BODIES for previews / collision checks (not printed)
// ============================================================================
module m_display(){
  color("royalblue") box(pcb_x0, pcb_x0+pcb_l, plate+glass_stack, plate+glass_stack+pcb_t, pcb_z0, pcb_z0+pcb_w);
  color("black") box(pcb_x0+5.29, pcb_x0+5.29+lcm_l, plate+0.04, plate+glass_stack, pcb_z0+(pcb_w-lcm_w)/2, pcb_z0+(pcb_w-lcm_w)/2+lcm_w);
  color("dimgray") box(pcb_x0+1.0, pcb_x0+4.0, plate+glass_stack+pcb_t, plate+glass_stack+pcb_t+2.5, pcb_z0+5.3, pcb_z0+25.7); // header body
  color("gold") box(pcb_x0+1.5-0.3, pcb_x0+1.5+0.3, plate+glass_stack+pcb_t, plate+glass_stack+pcb_t+8.4, pcb_z0+6.4, pcb_z0+24.6);
  color("black") box(pcb_x0+10, pcb_x0+40, plate+glass_stack+pcb_t, plate+glass_stack+pcb_t+smd_t, pcb_z0+8, pcb_z0+23);
}
module m_speaker(){ color("silver") box(sp_x0+0.2, sp_x0+0.2+spk, plate, plate+spk_t, zc-spk/2, zc+spk/2); }
module m_esp(){
  esp_x0 = hx0+hump_wall+0.4+0.2; yfloor = Ds+fl_t+hump_d-hump_wall;
  color("darkgreen") box(esp_x0, esp_x0+esp_l, yfloor-pad-esp_t, yfloor-pad, zc-esp_w/2, zc+esp_w/2);
  color("silver") box(esp_x0-0.0, esp_x0+6.5, yfloor-pad-esp_t-usb_h, yfloor-pad-esp_t, zc-usb_cw/2, zc+usb_cw/2);
  color("dimgray") box(esp_x0+9, esp_x0+19, yfloor-pad-esp_t-2.2, yfloor-pad-esp_t, zc-5, zc+5);
}
module m_amp(){
  esp_x0 = hx0+hump_wall+0.4; amp_x0 = esp_x0 + esp_pk[0] + 3.0 + 0.3; yfloor = Ds+fl_t+hump_d-hump_wall;
  color("purple") box(amp_x0, amp_x0+amp_l, yfloor-pad-amp_t, yfloor-pad, zc-amp_w/2, zc+amp_w/2);
  color("limegreen") box(amp_x0, amp_x0+8, yfloor-pad-amp_t-amp_top, yfloor-pad-amp_t, zc-amp_w/2+1, zc+amp_w/2-1);
}
module m_usbplug(){ // typical overmolded USB-C plug, 12 x 6.5, 25 long
  esp_x0 = hx0+hump_wall+0.4+0.2; yfloor = Ds+fl_t+hump_d-hump_wall;
  color("black") box(esp_x0-25, esp_x0, yfloor-pad-esp_t-usb_h/2-3.25, yfloor-pad-esp_t-usb_h/2+3.25, zc-6, zc+6);
}

module shell_c(){ color([0.85,0.62,0.35]) shell(); }
module cover_c(){ color([0.55,0.55,0.6]) cover(); }

if (part=="shell") translate([0,H,0]) rotate([90,0,0]) shell();
else if (part=="cover") translate([0,0,Ds+fl_t+hump_d]) rotate([-90,0,0]) cover();
else if (part=="antenna_base") antenna_base();
else if (part=="antenna_rod") antenna_rod();
else if (part=="fit_test") translate([0,H,0]) rotate([90,0,0]) intersection(){ shell(); translate([-5,-5,-5]) cube([W+10,plate+pocket_pcb_h+1+5,H+10]); }
else if (part=="assembled"){ shell_c(); cover_c(); m_display(); m_speaker(); m_esp(); m_amp(); m_usbplug(); }
else if (part=="exploded"){ shell_c(); translate([0,16,0]) { m_display(); m_speaker(); } translate([0,48,0]) { cover_c(); m_esp(); m_amp(); m_usbplug(); } }
else if (part=="shell_inside"){ shell_c(); m_display(); m_speaker(); }
else if (part=="cover_inside"){ cover_c(); m_esp(); m_amp(); }
else if (part=="section_z") difference(){ union(){ shell_c(); cover_c(); m_display(); m_speaker(); m_esp(); m_amp(); } translate([-30,-30,zc+0.2]) cube([W+60,Ds+60,H]); }
else if (part=="m_shell") shell();
else if (part=="m_cover") cover();
else if (part=="m_display") m_display();
else if (part=="m_speaker") m_speaker();
else if (part=="m_esp") m_esp();
else if (part=="m_amp") m_amp();
else if (part=="m_usbplug") m_usbplug();
else if (part=="shell_empty"){ shell_c(); }
else if (part=="cover_empty"){ cover_c(); }
