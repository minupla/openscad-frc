// FRC 2D Fabrication Patterns (Rounded Rectangles, Slots, Hex Bores, Bearing Seats, Grids, Isogrid)
use <units.scad>

// 2D rounded rectangle centered on origin (or bottom-left at [0,0] if center=false)
module frc_rounded_rect_2d(w, h, r = 3.175, center = true, $fn = 24) {
    eff_r = min(r, min(w, h) / 2 - 0.05);
    translate(center ? [0, 0] : [w / 2, h / 2])
        if (eff_r > 0.05) {
            offset(r = eff_r, $fn = $fn)
                square([w - 2 * eff_r, h - 2 * eff_r], center = true);
        } else {
            square([w, h], center = true);
        }
}

// 2D capsule / stadium slot centered on origin along +X axis
module frc_slot_2d(length, width, center = true, $fn = 24) {
    span = max(0, length - width);
    translate(center ? [0, 0] : [length / 2, width / 2])
        if (span > 0.02) {
            hull() {
                translate([-span / 2, 0]) circle(d = width, $fn = $fn);
                translate([ span / 2, 0]) circle(d = width, $fn = $fn);
            }
        } else {
            circle(d = width, $fn = $fn);
        }
}

// 2D hex bore (nominal = 0.5 or 0.375 inches)
module frc_hex_bore_2d(nominal_in = 0.5, clearance = 0.15) {
    af = nominal_in * 25.4 + clearance;
    circle(d = af / cos(30), $fn = 6);
}

// 2D circular bearing bore (1.125" = 28.575 mm standard 1/2" hex flanged bearing OD, etc.)
module frc_bearing_bore_2d(od = 28.575, clearance = 0.05, $fn = 64) {
    circle(d = od + clearance, $fn = $fn);
}

// 2D rectangular grid of holes centered around origin (defaults to 0.5" FRC pitch & #10 clearance 5.08mm)
module frc_grid_holes_2d(nx, ny, pitch_x = 12.7, pitch_y = 12.7, d = 5.08, center = true, $fn = 24) {
    ox = center ? -(nx - 1) * pitch_x / 2 : 0;
    oy = center ? -(ny - 1) * pitch_y / 2 : 0;
    for (ix = [0 : nx - 1], iy = [0 : ny - 1]) {
        translate([ox + ix * pitch_x, oy + iy * pitch_y])
            circle(d = d, $fn = $fn);
    }
}

// 2D circular bolt pattern
module frc_bolt_circle_2d(bcd = 50.8, count = 4, d = 5.08, start_angle = 45, $fn = 24) {
    for (i = [0 : count - 1]) {
        ang = start_angle + i * 360 / count;
        translate([bcd / 2 * cos(ang), bcd / 2 * sin(ang)])
            circle(d = d, $fn = $fn);
    }
}

// 2D REV ION MAXSpline bore (1.125" = 28.575 mm bearing circle + 6 radial spline keyways)
module frc_maxspline_bore_2d(clearance = 0.15) {
    base_d = 28.575 + clearance;
    lobe_od = 32.6 + clearance;
    lobe_w = 7.2 + clearance;
    union() {
        circle(d = base_d, $fn = 48);
        for (i = [0 : 5]) {
            rotate(i * 60)
                translate([0, -lobe_w / 2])
                    square([lobe_od / 2, lobe_w]);
        }
    }
}

// 2D panel mounting hole for standard Allen-Bradley 855PB Robot Signal Light (22.5 mm nominal)
module frc_rsl_hole_2d(clearance = 0.3) {
    circle(d = 22.5 + clearance, $fn = 36);
}

// 2D alternating isogrid pocket triangles inside a rectangular region centered at origin
module frc_isogrid_2d(region_w, region_h, pitch = 38.1, web = 6.35, fillet_r = 3.175, $fn = 20) {
    tri_w = max(8, pitch - web);
    tri_h = max(8, pitch * 0.866 - web);
    cols = max(1, floor((region_w - web) / pitch));
    rows = max(1, floor((region_h - web) / (pitch * 0.866)));
    x0 = -(cols - 1) * pitch / 2;
    y0 = -(rows - 1) * (pitch * 0.866) / 2;
    for (r = [0 : rows - 1], c = [0 : cols - 1]) {
        cx = x0 + c * pitch;
        cy = y0 + r * (pitch * 0.866);
        flip = ((r + c) % 2 == 1) ? 180 : 0;
        translate([cx, cy])
            rotate(flip)
                offset(r = fillet_r, $fn = $fn)
                    offset(delta = -fillet_r)
                        polygon(points = [
                            [-tri_w * 0.45, -tri_h * 0.38],
                            [ tri_w * 0.45, -tri_h * 0.38],
                            [ 0,             tri_h * 0.48]
                        ]);
    }
}
