// CADvent 2027 - Day 1: Stepped Mounting Block
// Material: Aluminum 6061 (density: 2.72 g/cm^3 / 0.09827 lb/in^3)
// PDF Ref: Volume = 1.183 in^3 (19.38 cm^3), Mass = 0.116 lb (52.71 g), SA = 9.677 in^2 (62.43 cm^2)

IN = 25.4;
$fn = 96;

/* [Dimensions (in)] */
length_in = 2.000;
width_in = 1.000;
base_h_in = 0.500;
step_len_in = 0.500;
total_h_in = 1.000;

base_hole_d_in = 0.201; // #7 drill / #10-32 clearance
base_hole_xs_in = [0.750, 1.250, 1.750];

step_hole_d_in = 0.159; // #21 drill / #10-32 tap
step_hole_ys_in = [0.250, 0.750];
step_hole_z_in = 0.750;

module day1_stepped_mounting_block() {
  eps = 0.02;
  color([0.78, 0.80, 0.83])
    difference() {
      // L-shaped profile in XZ extruded along +Y
      rotate([90, 0, 0])
        translate([0, 0, -width_in * IN])
          linear_extrude(height = width_in * IN, convexity = 4)
            polygon(points = [
              [0, 0],
              [length_in * IN, 0],
              [length_in * IN, base_h_in * IN],
              [step_len_in * IN, base_h_in * IN],
              [step_len_in * IN, total_h_in * IN],
              [0, total_h_in * IN]
            ]);

      // 3x Ø0.201 THRU vertical mounting holes
      for (hx = base_hole_xs_in) {
        translate([hx * IN, (width_in / 2) * IN, -eps])
          cylinder(h = base_h_in * IN + 2 * eps, d = base_hole_d_in * IN);
      }

      // 2x Ø0.159 THRU (#10-32) horizontal holes through step
      for (hy = step_hole_ys_in) {
        translate([-eps, hy * IN, step_hole_z_in * IN])
          rotate([0, 90, 0])
            cylinder(h = step_len_in * IN + 2 * eps, d = step_hole_d_in * IN);
      }
    }
}

day1_stepped_mounting_block();
