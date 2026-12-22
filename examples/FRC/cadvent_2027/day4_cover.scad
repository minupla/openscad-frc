// CADvent 2027 - Day 4: Cover (mm)
// Material: PETG (density: 1.301 g/cm^3 / 0.047 lb/in^3)
// PDF Ref: Volume = 1202014.542 mm^3 (1202.01 cm^3), Mass = 1563.821 g, SA = 258210.164 mm^2 (2582.1 cm^2)

$fn = 128;

/* [Dimensions (mm)] */
total_w = 328.0;
depth_y = 240.0;
total_h = 142.0;
wall_t = 10.0;
arch_r_in = 80.0;
arch_r_out = 90.0;
arch_cz = 52.0;
fillet_r_in = 5.0;   // Concave fillet on top of flange (inner corner)
fillet_r_out = 15.0; // Concentric bottom radius
corner_r_xy = 20.0;  // 4x outer flange corner radius
hole_dx = 280.0;
hole_dy = 175.0;
hole_d = 25.0;

function _arc_pts(cx, cz, r, a0, a1, n) =
  [for (i = [0 : n]) [cx + r * cos(a0 + (a1 - a0) * i / n), cz + r * sin(a0 + (a1 - a0) * i / n)]];

module day4_cover() {
  fx_c = arch_r_out + fillet_r_in; // 95.0 mm
  fz_c = wall_t + fillet_r_in;     // 15.0 mm
  half_w = total_w / 2;            // 164.0 mm
  n_arch = 96;
  n_fil = 32;

  // Symmetric thin-extrude arch profile in XZ (CCW)
  outer_edge = concat(
    [[-half_w, wall_t]],
    _arc_pts(-fx_c, fz_c, fillet_r_in, -90, 0, n_fil),
    _arc_pts(0, arch_cz, arch_r_out, 180, 0, n_arch),
    _arc_pts(fx_c, fz_c, fillet_r_in, 180, 270, n_fil),
    [[half_w, wall_t], [half_w, 0]]
  );
  inner_edge = concat(
    _arc_pts(fx_c, fz_c, fillet_r_out, -90, -180, n_fil),
    _arc_pts(0, arch_cz, arch_r_in, 0, 180, n_arch),
    _arc_pts(-fx_c, fz_c, fillet_r_out, 0, -90, n_fil),
    [[-half_w, 0]]
  );

  color([0.12, 0.36, 0.78])
    difference() {
      intersection() {
        rotate([90, 0, 0])
          linear_extrude(height = depth_y, center = true, convexity = 6)
            polygon(points = concat(outer_edge, inner_edge));

        // Trim 4 flange corners with R20.00 mm
        translate([0, 0, -1.0])
          linear_extrude(height = total_h + 2.0, convexity = 4)
            offset(r = corner_r_xy)
              square([total_w - 2 * corner_r_xy, depth_y - 2 * corner_r_xy], center = true);
      }

      // 4x Ø25.00 THRU mounting holes
      for (sx = [-1, 1], sy = [-1, 1]) {
        translate([sx * hole_dx / 2, sy * hole_dy / 2, -1.0])
          cylinder(h = wall_t + 2.0, d = hole_d);
      }
    }
}

day4_cover();
