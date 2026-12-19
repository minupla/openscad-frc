// FRC Structural Tubing & CNC Gusset Plates
use <units.scad>
use <patterns.scad>

// Parametric 6061-T6 aluminum box tube centered in X/Y, extruded along +Z (0..length)
// profile: "1x1" | "2x1" | "1.5x1.5" | "2x2"
module frc_box_tube(profile = "2x1", length = 508, wall = 3.175, holes = true,
                    hole_pitch = 12.7, hole_d = 5.08, name = "", color = [0.75, 0.77, 0.79, 1]) {
    dims = profile == "1x1"     ? [25.4, 25.4] :
           profile == "1.5x1.5" ? [38.1, 38.1] :
           profile == "2x2"     ? [50.8, 50.8] :
                                  [50.8, 25.4]; // "2x1"
    w = dims[0];
    h = dims[1];
    part_nm = name != "" ? name : str("Box Tube ", profile, " x ", round(length), "mm");
    n_holes = holes ? max(0, floor((length - hole_pitch) / hole_pitch)) : 0;
    z_start = n_holes > 0 ? (length - (n_holes - 1) * hole_pitch) / 2 : 0;

    part(part_nm, material = "6061-Al", process = "stock", color = color)
    color(color)
    difference() {
        linear_extrude(height = length, convexity = 6)
            difference() {
                frc_rounded_rect_2d(w, h, r = 2.0, center = true);
                frc_rounded_rect_2d(w - 2 * wall, h - 2 * wall, r = max(0.5, 2.0 - wall * 0.5), center = true);
            }
        if (holes && n_holes > 0) {
            for (i = [0 : n_holes - 1]) {
                hz = z_start + i * hole_pitch;
                // Wide face holes: 2x1 and 2x2 use 2 rows at +/- 0.5" (+/- 12.7mm); narrower profiles center
                if (w >= 48.0) {
                    for (sx = [-12.7, 12.7]) {
                        translate([sx, 0, hz])
                            rotate([90, 0, 0])
                                cylinder(h = h + 2, d = hole_d, center = true, $fn = 16);
                    }
                } else {
                    translate([0, 0, hz])
                        rotate([90, 0, 0])
                            cylinder(h = h + 2, d = hole_d, center = true, $fn = 16);
                }
                // Center holes on narrow edge if width allows
                if (w >= 24) {
                    translate([0, 0, hz])
                        rotate([0, 90, 0])
                            cylinder(h = w + 2, d = hole_d, center = true, $fn = 16);
                }
            }
        }
    }
}

// Parametric FRC gusset plate ("L", "T", "90_corner", "45_angle") with 0.5" or 1" grid holes
module frc_gusset_plate(kind = "90_corner", thickness = 3.175, leg_x = 76.2, leg_y = 76.2,
                        pitch = 25.4, hole_d = 5.08, name = "", material = "6061-Al",
                        color = [0.85, 0.87, 0.89, 1]) {
    part_nm = name != "" ? name : str("Gusset ", kind);
    edge_w = 25.4;
    part(part_nm, material = material, process = "cnc", thickness = thickness, color = color)
    color(color)
    linear_extrude(height = thickness, convexity = 8)
    difference() {
        union() {
            if (kind == "L") {
                offset(r = 3.175, $fn = 20) offset(delta = -3.175)
                polygon(points = [
                    [0, 0], [leg_x, 0], [leg_x, edge_w], [edge_w, edge_w], [edge_w, leg_y], [0, leg_y]
                ]);
            } else if (kind == "T") {
                offset(r = 3.175, $fn = 20) offset(delta = -3.175)
                polygon(points = [
                    [0, 0], [leg_x, 0], [leg_x, edge_w],
                    [leg_x / 2 + edge_w / 2, edge_w], [leg_x / 2 + edge_w / 2, leg_y],
                    [leg_x / 2 - edge_w / 2, leg_y], [leg_x / 2 - edge_w / 2, edge_w],
                    [0, edge_w]
                ]);
            } else if (kind == "45_angle") {
                // 45-degree angled gusset extending into (+X/+Y) diagonal arm
                arm = leg_y * 0.70710678;
                offset(r = 3.175, $fn = 20) offset(delta = -3.175)
                polygon(points = [
                    [0, 0], [leg_x, 0], [leg_x, edge_w],
                    [edge_w + arm, arm + edge_w], [arm, arm + edge_w], [0, edge_w]
                ]);
            } else {
                // "90_corner" triangular corner gusset
                offset(r = 3.175, $fn = 20) offset(delta = -3.175)
                polygon(points = [
                    [0, 0], [leg_x, 0], [leg_x, edge_w], [edge_w, leg_y], [0, leg_y]
                ]);
            }
        }
        // Standard FRC 0.5"/1.0" center-line hole rows
        nx = max(1, floor((leg_x - 12.7) / pitch));
        for (ix = [0 : nx - 1]) {
            translate([12.7 + ix * pitch, 12.7])
                circle(d = hole_d, $fn = 20);
        }
        if (kind == "45_angle") {
            ny45 = max(1, floor((leg_y - 12.7) / pitch));
            for (iy = [1 : ny45 - 1]) {
                d_step = iy * pitch;
                translate([12.7 + d_step * 0.70710678, 12.7 + d_step * 0.70710678])
                    circle(d = hole_d, $fn = 20);
            }
        } else {
            ny = max(1, floor((leg_y - 12.7) / pitch));
            cx_arm = (kind == "T") ? (leg_x / 2) : 12.7;
            for (iy = [1 : ny - 1]) {
                translate([cx_arm, 12.7 + iy * pitch])
                    circle(d = hole_d, $fn = 20);
            }
        }
    }
}
