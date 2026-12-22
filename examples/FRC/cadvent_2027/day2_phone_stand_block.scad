// CADvent 2027 - Day 2: Phone Stand Block
// Material: Red Oak (density: 0.77 g/cm^3 / 0.02782 lb/in^3)
// PDF Ref: Volume = 4.991 in^3 (81.79 cm^3), Mass = 0.139 lb (62.98 g), SA = 24.313 in^2 (156.86 cm^2)

IN = 25.4;
$fn = 96;

/* [Dimensions (in)] */
length_in = 3.125;
width_in = 2.375;
height_in = 0.750;
corner_r_in = 0.250;

slot_right_offset_in = 0.750; // From right edge to top-right corner of slot
slot_tilt_deg = 15.0;         // Angle of slot walls from vertical
slot_width_in = 0.500;        // Perpendicular slot width
slot_floor_min_in = 0.250;    // Height of lowest corner (bottom-left of slot)

module day2_phone_stand_block() {
  L = length_in * IN;
  W = width_in * IN;
  H = height_in * IN;
  R = corner_r_in * IN;

  a = slot_tilt_deg;
  w_s = slot_width_in * IN;
  z_bl = slot_floor_min_in * IN;
  z_br = z_bl + w_s * sin(a);

  p_tr = [L - slot_right_offset_in * IN, H];
  t_r = (H - z_br) / cos(a);
  p_br = [p_tr[0] + t_r * sin(a), z_br];
  p_bl = [p_br[0] - w_s * cos(a), z_bl];
  t_l = (H - z_bl) / cos(a);
  p_tl = [p_bl[0] - t_l * sin(a), H];

  // Extend top of cut slightly past Z = H for a clean Manifold boolean
  ext = 2.0;
  p_tr_ext = [p_tr[0] - ext * sin(a), p_tr[1] + ext * cos(a)];
  p_tl_ext = [p_tl[0] - ext * sin(a), p_tl[1] + ext * cos(a)];

  color([0.58, 0.36, 0.22])
    difference() {
      // Rounded rectangular block
      linear_extrude(height = H, convexity = 4)
        offset(r = R)
          translate([R, R])
            square([L - 2 * R, W - 2 * R]);

      // 15° angled phone slot cut across full Y width
      rotate([90, 0, 0])
        translate([0, 0, -W - 1.0])
          linear_extrude(height = W + 2.0, convexity = 4)
            polygon(points = [p_tl_ext, p_bl, p_br, p_tr_ext]);
    }
}

day2_phone_stand_block();
