// CADvent 2027 - Day 3: 3D Sweep Profile
// Material: Foamcore (density: 0.663 g/cm^3 / 0.02395 lb/in^3)
// PDF Ref: Volume = 378.479 in^3 (6202.15 cm^3), Mass = 9.065 lb (4112.03 g), SA = 514.268 in^2 (3317.85 cm^2)

IN = 25.4;

/* [Dimensions (in)] */
prof_w_in = 4.500;
prof_t_in = 2.250;
corner_r_in = 1.125;
arc_segs = 48;

function _day3_profile_2d(w, t, r, segs) =
  concat(
    [[-w / 2, 0], [w / 2, 0]],
    [for (i = [0 : segs]) [w / 2 - r + r * cos(i * 90 / segs), t - r + r * sin(i * 90 / segs)]],
    [for (i = [0 : segs]) [-w / 2 + r - r * sin(i * 90 / segs), t - r + r * cos(i * 90 / segs)]]
  );

// Five exact 45-degree mitered cross-section stations sharing (u, v) correspondence:
//   S0: start plane X = 0         (Seg 1 runs +X, flat at Y=0, rounded at Y=2.25, Z=0..4.5)
//   S1: miter plane X + Y = 20.0  (Seg 1 -> Seg 2 +Y, flat at X=20.0, rounded at X=17.75)
//   S2: miter plane X + Y = 26.0  (Seg 2 -> Seg 3 +X, flat at Y=6.0, rounded at Y=8.25)
//   S3: miter plane X + Z = 26.0  (Seg 3 -> Seg 4 +Z, X=21.5..26.0, Y=6.0..8.25)
//   S4: end plane Z = 12.0
function _day3_station_pt(s, u, v) =
  s == 0 ? [0,              v,       2.25 + u] :
  s == 1 ? [20.0 - v,       v,       2.25 + u] :
  s == 2 ? [20.0 - v,       6.0 + v, 2.25 + u] :
  s == 3 ? [23.75 - u,      6.0 + v, 2.25 + u] :
           [23.75 - u,      6.0 + v, 12.0];

module day3_sweep_profile() {
  prof = _day3_profile_2d(prof_w_in, prof_t_in, corner_r_in, arc_segs);
  n = len(prof);

  pts = [
    for (s = [0 : 4])
      for (p = prof)
        [for (c = _day3_station_pt(s, p[0], p[1])) c * IN]
  ];

  cap_start = [for (i = [n - 1 : -1 : 0]) i];
  cap_end = [for (i = [0 : n - 1]) 4 * n + i];
  sides = [
    for (s = [0 : 3])
      for (i = [0 : n - 1])
        let (j = (i + 1) % n)
          [s * n + i, s * n + j, (s + 1) * n + j, (s + 1) * n + i]
  ];

  color([0.92, 0.91, 0.88])
    polyhedron(points = pts, faces = concat([cap_start, cap_end], sides), convexity = 10);
}

day3_sweep_profile();
