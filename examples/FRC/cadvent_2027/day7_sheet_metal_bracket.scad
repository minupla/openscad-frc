// CADvent 2027 - Day 7: Sheet Metal Bracket
// Material: Polycarbonate (density: 1.19 g/cm^3 / 0.04299 lb/in^3)
// PDF Ref: Volume = 0.94 in^3 (15.41 cm^3), Mass = 0.04 lb (18.33 g), SA = 17.38 in^2 (112.13 cm^2)

IN = 25.4;
$fn = 128;

/* [Dimensions (in)] */
width_in = 2.000;
base_outer_len_in = 2.000;
vert_outer_h_in = 2.500;
thickness_in = 0.125;
inside_bend_r_in = 0.063;
k_factor = 0.45;

bearing_hole_d_in = 1.125;
bearing_hole_z_in = 1.500; // From bottom outer face (z = 0)

mount_hole_d_in = 0.201; // #7 drill / #10-32 clearance
mount_hole_pitch_in = 1.000; // CL SYM centered on base inner flat face

view_mode = "bent"; // ["bent":3D Bent Bracket, "flattened":Flattened Sheet Metal Pattern]

function arc_pts(cx, cz, r, a0, a1, n) = [
  for (i = [0 : n])
    let(a = a0 + (a1 - a0) * i / n)
    [cx + r * cos(a), cz + r * sin(a)]
];

module day7_bent_bracket() {
  eps = 0.02;
  r_in = inside_bend_r_in;
  t = thickness_in;
  r_out = r_in + t;
  base_fb = base_outer_len_in - r_out;

  profile_in = concat(
    [[0, 0]],
    arc_pts(base_fb, r_out, r_out, -90, 0, 64),
    [
      [base_outer_len_in, vert_outer_h_in],
      [base_outer_len_in - t, vert_outer_h_in],
    ],
    arc_pts(base_fb, r_out, r_in, 0, -90, 64),
    [[0, t]]
  );
  profile_mm = [for (p = profile_in) [p[0] * IN, p[1] * IN]];

  difference() {
    // Extrude XZ L-profile symmetrically along Y
    translate([0, (width_in / 2) * IN, 0])
      rotate([90, 0, 0])
        linear_extrude(height = width_in * IN, convexity = 6)
          polygon(points = profile_mm);

    // Ø1.125 THRU bearing hole centered on vertical leg, 1.500" from bottom
    translate([(base_fb - eps) * IN, 0, bearing_hole_z_in * IN])
      rotate([0, 90, 0])
        cylinder(h = (r_out + 2 * eps) * IN, d = bearing_hole_d_in * IN);

    // 4x Ø0.201 THRU (#10-32 clearance) mounting holes centered on base flat face
    for (sx = [-0.5, 0.5], sy = [-0.5, 0.5]) {
      translate([(base_fb / 2 + sx * mount_hole_pitch_in) * IN,
                 (sy * mount_hole_pitch_in) * IN,
                 -eps * IN])
        cylinder(h = (t + 2 * eps) * IN, d = mount_hole_d_in * IN);
    }
  }
}

module day7_flattened_pattern() {
  eps = 0.02;
  r_in = inside_bend_r_in;
  t = thickness_in;
  r_out = r_in + t;
  base_fb = base_outer_len_in - r_out;
  vert_fb = vert_outer_h_in - r_out;
  ba = (PI / 2) * (r_in + k_factor * t);
  flat_len = base_fb + vert_fb + ba;
  bearing_x = base_fb + ba + (bearing_hole_z_in - r_out);

  difference() {
    translate([0, -(width_in / 2) * IN, 0])
      cube([flat_len * IN, width_in * IN, t * IN]);

    // Ø1.125 THRU bearing hole unfolded
    translate([bearing_x * IN, 0, -eps * IN])
      cylinder(h = (t + 2 * eps) * IN, d = bearing_hole_d_in * IN);

    // 4x Ø0.201 THRU (#10-32 clearance) mounting holes
    for (sx = [-0.5, 0.5], sy = [-0.5, 0.5]) {
      translate([(base_fb / 2 + sx * mount_hole_pitch_in) * IN,
                 (sy * mount_hole_pitch_in) * IN,
                 -eps * IN])
        cylinder(h = (t + 2 * eps) * IN, d = mount_hole_d_in * IN);
    }
  }
}

color([0.85, 0.93, 0.99, 0.26]) {
  if (view_mode == "flattened") {
    day7_flattened_pattern();
  } else {
    day7_bent_bracket();
  }
}
