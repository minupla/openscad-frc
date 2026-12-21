// FRC Modular Planetary Gearboxes (Output Mounting Face at Z = 0, Housing Along -Z, Output Along +Z)
// Dimensions and masses match official REV Robotics, WCP, VEXpro, and AndyMark datasheets.
use <units.scad>
use <patterns.scad>

module _frc_hex_shaft_stub(len_mm, af_mm) {
    if (len_mm > 0.1) {
        color([0.78, 0.80, 0.83, 1])
            translate([0, 0, -0.05])
                linear_extrude(height = len_mm + 0.05, convexity = 4)
                    circle(d = af_mm / cos(30), $fn = 6);
    }
}

// REV MAXPlanetary Gearbox (REV-25-2109: 50.8 x 50.8 mm body, 61.9 mm side ears,
// 0-stage 38.1 mm + 12.7 mm per cartridge, 288 g base + 140 g/stage, 1/2" hex output)
module frc_maxplanetary(stages = 2, output_len_in = 1.5, color = [0.20, 0.21, 0.24, 1]) {
    st = max(0, round(stages));
    len_mm = 38.1 + st * 12.7;
    mass_g = 288 + st * 140;
    out_mm = output_len_in * 25.4;
    part(str("REV MAXPlanetary ", st, "-Stage"), material = "6061-Al", process = "cots",
         mass_g = mass_g, part_number = "REV-25-2109", vendor = "REV Robotics", color = color) {
        color(color) {
            translate([0, 0, -len_mm])
                linear_extrude(height = len_mm, convexity = 6)
                    frc_rounded_rect_2d(50.8, 50.8, r = 6.0, center = true);
            // Side flange ears for mounting / cartridge alignment
            translate([0, 0, -10.0])
                linear_extrude(height = 10.0, convexity = 4)
                    frc_rounded_rect_2d(61.9, 28.0, r = 4.0, center = true);
        }
        // Subtle cartridge band rings along -Z
        if (st > 0) {
            color([0.38, 0.40, 0.44, 1])
                for (i = [0 : st - 1]) {
                    translate([0, 0, -19.0 - i * 12.7])
                        linear_extrude(height = 2.0, convexity = 4)
                            frc_rounded_rect_2d(51.4, 51.4, r = 6.2, center = true);
                }
        }
        // 1.125" pilot boss along +Z
        color([0.75, 0.77, 0.80, 1])
            translate([0, 0, -0.05])
                cylinder(h = 2.55, d = 28.575, $fn = 48);
        _frc_hex_shaft_stub(out_mm, 12.7);
    }
}
module frc_maxplanetary_mount_2d() { frc_motor_mount_2d(28.7, 50.8, 4, 5.08, 45); }

// REV UltraPlanetary Gearbox (REV-41-1600: 36.0 x 36.0 mm stack,
// 24.0 mm output/input + 10.2 mm per cartridge, 67 g base + 35 g/stage, 3/8" hex output)
module frc_ultraplanetary(stages = 2, output_len_in = 1.0, color = [0.24, 0.25, 0.28, 1]) {
    st = max(0, round(stages));
    len_mm = 24.0 + st * 10.2;
    mass_g = 67 + st * 35;
    out_mm = output_len_in * 25.4;
    part(str("REV UltraPlanetary ", st, "-Stage"), material = "6061-Al", process = "cots",
         mass_g = mass_g, part_number = "REV-41-1600", vendor = "REV Robotics", color = color) {
        color(color)
            translate([0, 0, -len_mm])
                linear_extrude(height = len_mm, convexity = 6)
                    frc_rounded_rect_2d(36.0, 36.0, r = 5.0, center = true);
        if (st > 0) {
            color([0.90, 0.42, 0.10, 1])
                for (i = [0 : st - 1]) {
                    translate([0, 0, -12.0 - i * 10.2])
                        linear_extrude(height = 1.8, convexity = 4)
                            frc_rounded_rect_2d(36.6, 36.6, r = 5.2, center = true);
                }
        }
        color([0.75, 0.77, 0.80, 1])
            translate([0, 0, -0.05])
                cylinder(h = 2.05, d = 14.0, $fn = 36);
        _frc_hex_shaft_stub(out_mm, 9.525);
    }
}
module frc_ultraplanetary_mount_2d() {
    circle(d = 14.2, $fn = 36);
    frc_bolt_circle_2d(bcd = 28.0, count = 6, d = 3.4, start_angle = 0, $fn = 20);
}

// WCP PlanetaryX Gearbox (WCP-1476: 50.8 x 63.5 mm housing,
// 25.4 mm base + 19.05 mm per stage, 230 g base + 172 g/stage, 1/2" hex socket or shaft)
module frc_planetary_x(stages = 2, output_len_in = 0, color = [0.18, 0.20, 0.22, 1]) {
    st = max(0, round(stages));
    len_mm = 25.4 + st * 19.05;
    mass_g = 230 + st * 172;
    out_mm = output_len_in * 25.4;
    part(str("WCP PlanetaryX ", st, "-Stage"), material = "6061-Al", process = "cots",
         mass_g = mass_g, part_number = "WCP-1476", vendor = "WCP", color = color) {
        color(color)
            translate([0, 0, -len_mm])
                linear_extrude(height = len_mm, convexity = 6)
                    difference() {
                        frc_rounded_rect_2d(63.5, 50.8, r = 6.0, center = true);
                        if (out_mm <= 0.1) {
                            circle(d = 12.85 / cos(30), $fn = 6);
                        }
                    }
        // 1.125" pilot collar (hollow when female socket)
        color([0.75, 0.77, 0.80, 1])
            translate([0, 0, -0.05])
                linear_extrude(height = 2.55, convexity = 6)
                    difference() {
                        circle(d = 28.575, $fn = 48);
                        if (out_mm <= 0.1) {
                            circle(d = 12.85 / cos(30), $fn = 6);
                        }
                    }
        _frc_hex_shaft_stub(out_mm, 12.7);
    }
}
module frc_planetary_x_mount_2d() { frc_motor_mount_2d(28.7, 50.8, 4, 5.08, 45); }

// VEXpro VersaPlanetary v2 (217-2625: 40.6 x 40.6 mm housing,
// 33.0 mm base + 15.5 mm per stage, 163 g base + 65 g/stage, 1/2" hex output)
module frc_versaplanetary(stages = 2, output_len_in = 1.5, color = [0.22, 0.24, 0.26, 1]) {
    st = max(0, round(stages));
    len_mm = 33.0 + st * 15.5;
    mass_g = 163 + st * 65;
    out_mm = output_len_in * 25.4;
    part(str("VersaPlanetary v2 ", st, "-Stage"), material = "6061-Al", process = "cots",
         mass_g = mass_g, part_number = "217-2625", vendor = "VEXpro", color = color) {
        color(color)
            translate([0, 0, -len_mm])
                linear_extrude(height = len_mm, convexity = 6)
                    frc_rounded_rect_2d(40.6, 40.6, r = 4.5, center = true);
        // Output ring flange
        color([0.14, 0.14, 0.16, 1])
            translate([0, 0, -8.0])
                cylinder(h = 8.0, d = 50.8, $fn = 36);
        color([0.75, 0.77, 0.80, 1])
            translate([0, 0, -0.05])
                cylinder(h = 2.55, d = 28.575, $fn = 48);
        _frc_hex_shaft_stub(out_mm, 12.7);
    }
}
module frc_versaplanetary_mount_2d() { frc_motor_mount_2d(28.7, 46.6, 4, 5.08, 45); }

// AndyMark 57 Sport Planetary Gearbox (57.2 x 57.2 mm body,
// 61.0 mm 1-stage + 13.0 mm per extra stage, 345 g 1-stage + 95 g/extra stage, 1/2" hex output)
module frc_sport_gearbox(stages = 2, output_len_in = 1.5, color = [0.18, 0.22, 0.30, 1]) {
    st = max(1, round(stages));
    len_mm = 61.0 + (st - 1) * 13.0;
    mass_g = 345 + (st - 1) * 95;
    out_mm = output_len_in * 25.4;
    part(str("AndyMark 57 Sport ", st, "-Stage"), material = "6061-Al", process = "cots",
         mass_g = mass_g, part_number = "57-Sport", vendor = "AndyMark", color = color) {
        color(color)
            translate([0, 0, -len_mm])
                linear_extrude(height = len_mm, convexity = 6)
                    frc_rounded_rect_2d(57.2, 57.2, r = 5.0, center = true);
        color([0.75, 0.77, 0.80, 1])
            translate([0, 0, -0.05])
                cylinder(h = 2.55, d = 28.575, $fn = 48);
        _frc_hex_shaft_stub(out_mm, 12.7);
    }
}
module frc_sport_gearbox_mount_2d() { frc_motor_mount_2d(28.7, 50.8, 4, 5.08, 45); }
