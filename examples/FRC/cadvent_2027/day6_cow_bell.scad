// CADvent 2027 - Day 6: Cow Bell with Handle
// Bell Material: PETG (density: 1.301 g/cm^3 / 0.047 lb/in^3)
//   PDF Ref (Bell Only): Volume = 5.157 in^3 (84.51 cm^3), Mass = 0.242 lb (109.94 g), SA = 104.468 in^2 (673.98 cm^2)
// Handle Material: Aluminum 6061 (density: 2.72 g/cm^3 / 0.09827 lb/in^3)
//   PDF Ref (Handle Only): Mass = 0.084 lb (38.18 g)

IN = 25.4;
$fn = 96;

/* [Assembly Options] */
part_view = "assembly"; // ["assembly", "bell", "handle"]
explode_in = 0.0;       // [0:0.1:3.0]

/* [Bell Dimensions (in)] */
bot_lx_in = 4.000;
bot_ly_in = 2.500;
top_lx_in = 3.000;
top_ly_in = 1.500;
bell_h_in = 5.000;
fillet_r_in = 0.500;
wall_t_in = 0.100;
mount_hole_d_in = 0.375;

/* [Handle Dimensions (in)] */
handle_total_len_in = 4.100;
handle_hex_af_in = 0.500;
handle_boss_len_in = 0.100;
handle_boss_d_in = 0.375;
tap_drill_d_in = 0.201; // 1/4-20 UNC tap drill
tap_drill_depth_in = 0.625;

// Rounded-rectangle ring points at height z (CCW in XY, constant vertex count 4*(segs+1))
function _rrect_ring(hx, hy, r, z, segs) =
  concat(
    [for (i = [0 : segs]) [ (hx + r * cos(i * 90 / segs)) * IN,  (hy + r * sin(i * 90 / segs)) * IN, z * IN]],
    [for (i = [0 : segs]) [(-hx - r * sin(i * 90 / segs)) * IN,  (hy + r * cos(i * 90 / segs)) * IN, z * IN]],
    [for (i = [0 : segs]) [(-hx - r * cos(i * 90 / segs)) * IN, (-hy - r * sin(i * 90 / segs)) * IN, z * IN]],
    [for (i = [0 : segs]) [ (hx + r * sin(i * 90 / segs)) * IN, (-hy - r * cos(i * 90 / segs)) * IN, z * IN]]
  );

// Closed solid loft + rolling-ball top fillet, offset inward by t_off
module _bell_shell_solid(t_off = 0.0, z_bot = 0.0, corner_segs = 18, fil_segs = 28) {
  slope = (bot_lx_in - top_lx_in) / (2 * bell_h_in); // 0.1
  alpha = atan(slope);
  sec_a = sqrt(1 + slope * slope);

  r_f = fillet_r_in - t_off;
  z_c = bell_h_in - fillet_r_in; // 4.500"
  hx_c = bot_lx_in / 2 - slope * z_c - fillet_r_in * sec_a;
  hy_c = bot_ly_in / 2 - slope * z_c - fillet_r_in * sec_a;
  z_tan = z_c + r_f * sin(alpha);
  r_wall = r_f * cos(alpha);

  // Bottom ring (optionally extended down for clean inner cavity cut)
  hx_b = bot_lx_in / 2 - slope * z_bot - t_off * sec_a - r_wall;
  hy_b = bot_ly_in / 2 - slope * z_bot - t_off * sec_a - r_wall;

  // Rings: bottom -> tangent -> fillet arc up to flat top
  rings = concat(
    [_rrect_ring(hx_b, hy_b, r_wall, z_bot, corner_segs)],
    [
      for (i = [0 : fil_segs])
        let (
          phi = alpha + (90 - alpha) * i / fil_segs,
          z_p = z_c + r_f * sin(phi),
          r_p = max(0.002, r_f * cos(phi))
        )
          _rrect_ring(hx_c, hy_c, r_p, z_p, corner_segs)
    ]
  );

  nr = len(rings);
  n = len(rings[0]);
  pts = [for (ring = rings) for (p = ring) p];

  cap_bot = [for (i = [n - 1 : -1 : 0]) i];
  cap_top = [for (i = [0 : n - 1]) (nr - 1) * n + i];
  sides = [
    for (k = [0 : nr - 2])
      for (i = [0 : n - 1])
        let (j = (i + 1) % n)
          [k * n + i, k * n + j, (k + 1) * n + j, (k + 1) * n + i]
  ];

  polyhedron(points = pts, faces = concat([cap_bot, cap_top], sides), convexity = 8);
}

module day6_bell() {
  color([0.78, 0.08, 0.10])
    difference() {
      _bell_shell_solid(t_off = 0.0, z_bot = 0.0);
      _bell_shell_solid(t_off = wall_t_in, z_bot = -0.05);
      translate([0, 0, (bell_h_in - wall_t_in - 0.1) * IN])
        cylinder(h = (wall_t_in + 0.25) * IN, d = mount_hole_d_in * IN);
    }
}

module day6_handle() {
  hex_r = (handle_hex_af_in / 2) / cos(30);
  color([0.78, 0.80, 0.83])
    difference() {
      union() {
        // Lower Ø0.375" shoulder boss seating into bell roof
        cylinder(h = handle_boss_len_in * IN, d = handle_boss_d_in * IN);
        // Upper 1/2" hex bar handle
        translate([0, 0, handle_boss_len_in * IN])
          cylinder(h = (handle_total_len_in - handle_boss_len_in) * IN, r = hex_r * IN, $fn = 6);
      }
      // 1/4-20 tapped mounting bore (tap drill Ø0.201 x 0.625 deep)
      translate([0, 0, -0.02])
        cylinder(h = tap_drill_depth_in * IN + 0.02, d = tap_drill_d_in * IN);
    }
}

if (part_view == "bell") {
  day6_bell();
} else if (part_view == "handle") {
  day6_handle();
} else {
  day6_bell();
  translate([0, 0, (bell_h_in - wall_t_in + explode_in) * IN])
    day6_handle();
}
