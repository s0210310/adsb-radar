// Desk case for the ADS-B radar. All sizes in millimetres.
// Choose what to show in "part", then F6 and export as STL. Printed parts: shell, base, knob.
part = "assembly";  // [assembly, cutaway, shell, base, knob, fit_test]

/* [Measured] */
glass_h        = 1.88;  // front of the circuit board to front of the glass
board_t        = 1.72;  // display circuit board
disp_hole_x    = 29.81; // display holes, centre to centre, sideways
disp_hole_y    = 31.55; // and lengthwise (measured 31.27, but the printed holes were 0.2 to 0.4 too close)
disp_w         = 36.02; // display circuit board
disp_l         = 44.12;
esp_w          = 28.5;  // ESP32 board
esp_l          = 51.8;
esp_hole_x     = 23.07; // ESP32 holes, centre to centre
esp_hole_y     = 47.21;
thread_d       = 6.84;  // encoder
thread_l       = 6.82;
shaft_d        = 6.0;   // over the ribs (5.7 between them)
click          = 1.0;   // the shaft moves this far when pressed

/* [Checked by printing] */
glass_d        = 35.6;  // display glass, across (only for the preview)
glass_offset   = 1.2;   // from the first test print: centre of the glass is this far below the centre of the 4 holes (pins at top)
glass_shift    = 0.25;  // and this far to the left, seen from the front
disp_above     = 22.3;  // from the first test print: centre of the holes to the board edge at the pins
usb_overhang   = 2;     // USB-C socket sticks out past the board (only for the preview)
shaft_l        = 19.8;  // front of the encoder body to the tip of the shaft
tab_r          = 6.3;   // small tab on the front of the encoder: distance from the shaft

/* [Design] */
tilt           = 20;    // face leans back this many degrees
inner_w        = 40;
wall           = 2.5;
face_t         = 3;     // front wall
face_l         = 76.5;   // front wall, bottom to top
depth          = 79;
back_t         = 3;
floor_t        = 3.5;
knob_v         = 17;    // knob centre, from the bottom along the face
glass_v        = 48.5;  // screen centre
opening_d      = 33.2;  // the picture itself is 32.4
knob_d         = 21;
esp_grip       = 2;     // height of the part of the posts that holds the thread
esp_post       = 5.5;   // the ESP32 lies with its parts down and its pins up
gap            = 0.25;  // play between base and shell
m25_pilot      = 2.1;   // hole for an M2.5 screw to cut its own thread
m3_pilot       = 2.7;   // printed: 2.6 was too tight and cracked the posts, 2.8 too loose
m3_clear       = 3.2;
m2_pilot       = 1.6;
knob_gap       = 1.8;   // knob to face; must be more than the click

/* [Hidden] */
$fn = 64;
e = 0.01;
outer_w = inner_w + 2 * wall;
holes_v = glass_v + glass_offset;
esp_back = depth - back_t - 1;          // edge of the ESP32 board at the USB end
esp_z = floor_t + esp_post;             // side of the board that rests on the posts
usb_z = esp_z - 1.6;
boss_x = inner_w / 2 - 3.8;             // case screws
front_screw_y = 9.5;
back_screw_z = 45;

// Drawing on the face: x to the right, y up along the face, z towards the viewer, 0 = outside.
module on_face() rotate([90 - tilt, 0, 0]) children();

module mirrored() for (s = [-1, 1]) scale([s, 1, 1]) children();

module face_outline(inset, r) translate([-outer_w / 2 + inset, -60])
  hull() {
    square([outer_w - 2 * inset, 1]);
    for (x = [r, outer_w - 2 * inset - r]) translate([x, face_l + 60 - inset - r]) circle(r);
  }

module block(grow = 0) translate([-100, -100, -grow]) cube([200, 100 + depth + grow, 200]);

// Outside of the case, solid
module outside() intersection() {
  on_face() {
    translate([0, 0, -150]) linear_extrude(149) face_outline(0, 5);
    hull() {
      translate([0, 0, -1 - e]) linear_extrude(e) face_outline(0, 5);
      translate([0, 0, -e]) linear_extrude(e) face_outline(1, 4);
    }
  }
  block();
}

// Inside of the shell, made smaller by g
module inside(g = 0) on_face()
  translate([0, 0, -150]) linear_extrude(150 - face_t - g) face_outline(wall + g, 2.5);

// Screw hole along -z from the surface at z = 0; takes flat and countersunk heads.
module screw_head(t) translate([0, 0, -t - 1]) {
  cylinder(d = 2.9, h = t + 2);
  translate([0, 0, t + 1 - 2.25]) cylinder(d1 = 2.9, d2 = 5.4, h = 1.25);
  translate([0, 0, t + 1 - 1]) cylinder(d = 5.4, h = 2);
}

module shell() difference() {
  union() {
    difference() {
      outside();
      inside();
    }
    intersection() {
      outside();
      union() {
        mirrored() translate([boss_x - 3.7, 0, floor_t + 0.15]) cube([10, 14, 10.5]);
        mirrored() hull() {
          translate([boss_x - 3.7, depth - back_t - 0.1 - 9, back_screw_z - 3.8]) cube([10, 9, 15]);
          translate([inner_w / 2, depth - back_t - 26, back_screw_z + 14]) cube([1, 1, 1]);
        }
        on_face() display_holes() translate([0, 0, -face_t - glass_h]) cylinder(d = 4, h = glass_h + 1);
      }
    }
  }
  on_face() {
    translate([0, glass_v, 0]) {  // window with a sloped edge
      translate([0, 0, -face_t - 1]) cylinder(d = opening_d, h = 20, $fn = 160);
      translate([0, 0, -face_t + 1]) cylinder(d1 = opening_d, d2 = opening_d + 2 * (face_t - 1), h = face_t - 1 + e, $fn = 160);
    }
    translate([0, knob_v, -face_t - 1]) cylinder(d = thread_d + 0.36, h = 20);
    for (s = [-1, 1]) translate([s * tab_r - 0.9, knob_v - 1.4, -face_t - 1]) cube([1.8, 2.8, 2.4]);  // encoder tab, left or right
    translate([glass_shift - 11.5, holes_v + disp_above - 3.3, -face_t - 1]) cube([23, 4, 2]);  // room for the soldered pins
    display_holes() translate([0, 0, -face_t - glass_h - 1]) cylinder(d = m2_pilot, h = glass_h + face_t - 0.8 + 1);
  }
  mirrored() translate([boss_x, front_screw_y, 0]) cylinder(d = m25_pilot, h = 12.5);
  mirrored() translate([boss_x, depth, back_screw_z]) rotate([90, 0, 0]) cylinder(d = m25_pilot, h = 11);
}

module display_holes() for (x = [-1, 1], y = [-1, 1])
  translate([glass_shift + x * disp_hole_x / 2, holes_v + y * disp_hole_y / 2, 0]) children();

module esp_holes() for (x = [-1, 1], y = [-1, 1])
  translate([x * esp_hole_x / 2, esp_back - esp_l / 2 + y * esp_hole_y / 2, 0]) children();

module base() difference() {
  union() {
    intersection() {
      inside(gap);
      block();
      union() {
        translate([-50, -50, 0]) cube([100, 200, floor_t]);
        translate([-50, depth - back_t, 0]) cube([100, back_t, 100]);
        mirrored() translate([17, 0, 0]) rotate([90, 0, 90]) linear_extrude(2.4)  // stiffeners
          polygon([[depth - back_t - 14, floor_t - 1], [depth - back_t + 1, floor_t - 1], [depth - back_t + 1, floor_t + 16], [depth - back_t, floor_t + 16]]);
      }
    }
    // The strong lower part of each post holds the thread. The upper part only supports the
    // board and is flat on the inside, to stay clear of the buttons beside the holes.
    intersection() {
      esp_holes() translate([0, 0, floor_t - e]) cylinder(d = 8, h = esp_grip);
      translate([-50, 0, 0]) cube([100, depth - 1, 50]);
    }
    intersection() {
      esp_holes() translate([0, 0, floor_t - e]) cylinder(d = 7, h = esp_post);
      mirrored() translate([esp_hole_x / 2 - 2.1, 0, 0]) cube([10, depth - 1, 50]);
    }
  }
  esp_holes() translate([0, 0, 1.6]) cylinder(d = m3_pilot, h = 20);
  esp_holes() translate([0, 0, floor_t + esp_grip]) cylinder(d = m3_clear, h = 20);
  mirrored() translate([boss_x, front_screw_y, 0]) rotate([180, 0, 0]) screw_head(floor_t);
  mirrored() translate([boss_x, depth, back_screw_z]) rotate([-90, 0, 0]) screw_head(back_t);
  // USB-C, large enough for the plug's plastic
  hull() mirrored() translate([13 / 2 - 3.7, depth - back_t - 1, usb_z]) rotate([-90, 0, 0]) cylinder(d = 7.4, h = back_t + 2);
  for (x = [-2 : 2]) hull() for (z = [21, 37])  // air
    translate([x * 5, depth - back_t - 1, z]) rotate([-90, 0, 0]) cylinder(d = 2.4, h = back_t + 2);
}

// Drawn as printed: top of the knob down. Covers the nut.
knob_h = shaft_l - face_t - knob_gap + 1.5;
module knob() difference() {
  hull() {
    cylinder(d = knob_d - 3, h = e);
    translate([0, 0, 1.5]) cylinder(d = knob_d, h = knob_h - 1.5);
  }
  for (a = [0 : 20 : 359]) rotate(a) translate([knob_d / 2 + 0.55, 0, -1]) cylinder(d = 2.2, h = knob_h + 2, $fn = 24);
  translate([0, 0, 1.5]) cylinder(d = shaft_d + 0.1, h = knob_h);
  translate([0, 0, knob_h - 4]) cylinder(d = 14.5, h = 5);
  translate([0, 0, knob_h - 4 - 0.8]) cylinder(d1 = shaft_d + 0.1, d2 = shaft_d + 1.7, h = 0.81);
}

// Upper part of the face with the start of the top wall: a short print to try the display.
module fit_test() intersection() {
  rotate([180, 0, 0]) rotate([tilt - 90, 0, 0]) shell();
  translate([-50, -face_l - 1, 0]) cube([100, face_l + 1 - 26, 10]);
}

// The bought parts, simplified, to check that everything fits
module display() on_face() translate([0, 0, -face_t]) {
  translate([0, glass_v, -glass_h]) cylinder(d = glass_d, h = glass_h - e);
  difference() {
    translate([glass_shift - disp_w / 2, holes_v + disp_above - disp_l, -glass_h - board_t]) cube([disp_w, disp_l, board_t - e]);
    display_holes() translate([0, 0, -10]) cylinder(d = 2.1, h = 20);
  }
  translate([-10.2, holes_v + disp_above - 3, -glass_h - board_t - 9]) cube([20.4, 2.6, 9.1]);  // pins
  translate([-9.5, holes_v + disp_above - 2.4, -glass_h - e]) cube([19, 1.4, 1.8]);  // and their solder
}
module encoder() on_face() translate([0, knob_v, -face_t]) {
  translate([-7.9, -6.4, -6.5]) cube([15.8, 12.8, 6.5 - e]);
  translate([-7.9, -6, -11.5]) cube([15.8, 12, 5.1]);  // legs
  translate([tab_r - 0.45, -1, -1]) cube([0.9, 2, 2.1]);  // tab
  cylinder(d = thread_d, h = thread_l);
  cylinder(d = shaft_d, h = shaft_l);
  translate([0, 0, face_t + e]) cylinder(d = 12.5, h = 2.6, $fn = 6);  // nut
}
module esp32() translate([0, esp_back - esp_l / 2, esp_z + e]) {
  difference() {
    translate([-esp_w / 2, -esp_l / 2, 0]) cube([esp_w, esp_l, 1.6]);
    for (x = [-1, 1], y = [-1, 1]) translate([x * esp_hole_x / 2, y * esp_hole_y / 2, -1]) cylinder(d = 3, h = 9);
  }
  mirrored() translate([11.4, -18.5, 1.5]) cube([2.6, 38, 8.5]);
  translate([-9, -esp_l / 2, -3.2]) cube([18, 26, 3.3]);
  mirrored() translate([6.2, esp_l / 2 - 3.9, -3.5]) cube([3, 3.4, 3.6]);  // buttons
  translate([-4.5, esp_l / 2 - 7, -3.2]) cube([9, 7 + usb_overhang, 3.3]);
}
module knob_in_place() on_face() translate([0, knob_v, knob_gap + knob_h]) rotate([180, 0, 0]) knob();

module assembly() {
  color("#2f3437") shell();
  color("#5b646b") base();
  color("#e8a13a") knob_in_place();
  color("#1b4fa0") display();
  color("#9aa5ad") encoder();
  color("#146b3a") esp32();
}

if (part == "assembly") assembly();
if (part == "cutaway") intersection() { assembly(); translate([0, -50, -1]) cube(200); }
if (part == "shell") translate([0, 0, 0]) rotate([180, 0, 0]) rotate([tilt - 90, 0, 0]) shell();
if (part == "base") base();
if (part == "knob") knob();
if (part == "fit_test") fit_test();
// for the automatic check
if (part == "shell_at") shell();
if (part == "knob_at") knob_in_place();
if (part == "knob_pressed") on_face() translate([0, 0, -click]) rotate([tilt - 90, 0, 0]) knob_in_place();
if (part == "display_at") display();
if (part == "shaft_only") on_face() translate([0, knob_v, thread_l - face_t + e]) cylinder(d = 7, h = 30);
if (part == "encoder_at") encoder();
if (part == "esp32_at") esp32();
