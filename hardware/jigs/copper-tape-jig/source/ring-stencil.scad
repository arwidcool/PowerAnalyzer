// Pencil stencil for the copper tape rings. Drawn as printed: pencil side on the bed, tape groove up.
hole     = 6.5;   // ring hole
small    = 9.5;   // small ring outside
big      = 14.5;  // big ring outside
pencil   = 0.5;   // pencil line width; the window is wider by this much
tape_w   = 10;    // tape width
clear    = 0.3;   // side play of the tape
groove   = 0.2;   // groove depth, one layer
thick    = 1.6;   // plate
flare    = 0.35;  // window wider at the pencil side, room for the pencil cone
bridge   = 1.2;   // bars that hold the middle disc
n_small  = 6;
n_big    = 2;
wall     = 5;     // frame, also the tape stop
p_small  = small + 2.5;
p_big    = big + 3;
$fn = 128;

w1 = tape_w + clear; w2 = 2 * tape_w + clear;
len = wall + (n_small - 1) * p_small + small + 2 * pencil + wall;
wid = 3 * wall + w1 + w2;
y1 = wall + w1 / 2; y2 = 2 * wall + w1 + w2 / 2;

module window(d) {
  web = thick - groove; do = (d + pencil) / 2; di = (hole - pencil) / 2;
  difference() {
    translate([0, 0, -0.01]) cylinder(h = web + 0.02, r1 = do + flare, r2 = do);
    translate([0, 0, -0.02]) cylinder(h = web + 0.04, r1 = di - flare, r2 = di);
    for (a = [90, 210, 330]) rotate(a) translate([0, -bridge / 2, -1]) cube([d, bridge, thick + 2]);
  }
}
module lane(y, w) {
  translate([wall, y - w / 2, thick - groove]) cube([len, w, 1]);
  translate([len, y, thick - groove]) linear_extrude(1) polygon([[-4, -w/2], [0.1, -w/2 - 1.5], [0.1, w/2 + 1.5], [-4, w/2]]);
}
module label(t, x, y) translate([x, y, -0.01]) mirror([1, 0, 0]) linear_extrude(0.4)
  text(t, size = 5, font = "Arial:style=Bold", halign = "center", valign = "center");

difference() {
  linear_extrude(thick) offset(3) offset(-3) square([len, wid]);
  lane(y1, w1); lane(y2, w2);
  for (i = [0 : n_small - 1]) translate([wall + (small + 2 * pencil) / 2 + i * p_small, y1, 0]) window(small);
  for (i = [0 : n_big - 1]) translate([wall + (big + 2 * pencil) / 2 + i * p_big, y2, 0]) window(big);
  label("2 TAPES", 57, y2);
}
