// FRC Standard Brushless Motors & 2D Mounting Patterns
// All motors align with mounting face at Z = 0, body along -Z, pilot boss & shaft along +Z.
// Dimensions and masses match official WCP, CTRE, VEXpro, and REV Robotics datasheets.
use <units.scad>
use <patterns.scad>

// Generic 2D motor mount cutout (pilot bore + bolt circle)
module frc_motor_mount_2d(pilot_d = 19.2, bcd = 50.8, bolts = 4, bolt_d = 5.08, start_angle = 45) {
    circle(d = pilot_d, $fn = 48);
    frc_bolt_circle_2d(bcd = bcd, count = bolts, d = bolt_d, start_angle = start_angle, $fn = 24);
}

// Helper for cylindrical motor shell + shaft + spline/boss
module _frc_motor_body(name, pn, vendor, mass_g, od, len, pilot_d, pilot_h, shaft_d, shaft_len,
                       bcd, bolts, body_color, cap_color = [0.22, 0.22, 0.25, 1]) {
    part(name, material = "6061-Al", process = "cots", mass_g = mass_g, part_number = pn,
         vendor = vendor, color = body_color) {
        // Main housing along -Z from mounting face Z = 0
        color(body_color)
            translate([0, 0, -len * 0.72])
                cylinder(h = len * 0.72, d = od, $fn = 48);
        color(cap_color)
            translate([0, 0, -len])
                cylinder(h = len * 0.28 + 0.05, d = od * 0.96, $fn = 48);
        // Pilot boss at +Z
        if (pilot_h > 0) {
            color([0.75, 0.77, 0.80, 1])
                cylinder(h = pilot_h, d = pilot_d, $fn = 48);
        }
        // Output shaft along +Z
        color([0.82, 0.84, 0.86, 1])
            cylinder(h = shaft_len, d = shaft_d, $fn = 24);
    }
}

// WCP / CTRE Kraken X60 (WCP-0940: 60mm OD x 75mm long, 544 g / 1.20 lb,
// 2.00" / 50.8mm #10-32 bolt circle, 0.750" x 0.1875" pilot, 8mm OD x 1.250" SplineXS shaft)
module frc_motor_kraken_x60(color = [0.16, 0.16, 0.18, 1]) {
    _frc_motor_body("Kraken X60", "WCP-0940", "WCP/CTRE", 544, 60.0, 75.0, 19.05, 4.76, 8.0, 31.75,
                    50.8, 4, color, [0.10, 0.45, 0.22, 1]);
}
module frc_kraken_x60_mount_2d() { frc_motor_mount_2d(19.2, 50.8, 4, 5.08, 45); }

// WCP / CTRE Kraken X44 (WCP-0941: 44mm OD x 75mm long, 340 g / 0.75 lb,
// 1.375" / 34.925mm #10-32 bolt circle, 0.750" x 0.1875" pilot, 8mm OD x 1.250" SplineXS shaft)
module frc_motor_kraken_x44(color = [0.16, 0.16, 0.18, 1]) {
    _frc_motor_body("Kraken X44", "WCP-0941", "WCP/CTRE", 340, 44.0, 75.0, 19.05, 4.76, 8.0, 31.75,
                    34.925, 4, color, [0.10, 0.45, 0.22, 1]);
}
module frc_kraken_x44_mount_2d() { frc_motor_mount_2d(19.2, 34.925, 4, 5.08, 45); }

// VEXpro / CTRE Falcon 500 (217-6515: 60mm OD x 81mm long, 500 g / 1.10 lb,
// 2.00" / 50.8mm #10-32 x4 bolt circle, 0.750" x 0.125" pilot, 14T 20DP spline x 1.00" shaft)
module frc_motor_falcon_500(color = [0.14, 0.14, 0.16, 1]) {
    _frc_motor_body("Falcon 500", "217-6515", "VEXpro/CTRE", 500, 60.0, 81.0, 19.05, 3.18, 11.4, 25.4,
                    50.8, 4, color, [0.65, 0.15, 0.15, 1]);
}
module frc_falcon_500_mount_2d() { frc_motor_mount_2d(19.2, 50.8, 4, 5.08, 45); }

// REV NEO Brushless Motor (REV-21-1650: 60mm OD x 58.25mm long, 425 g / 0.938 lb,
// 2.00" / 50.8mm #10-32 x4 CIM bolt circle, 0.750" pilot, 8mm shaft)
module frc_motor_neo(color = [0.22, 0.24, 0.27, 1]) {
    _frc_motor_body("REV NEO", "REV-21-1650", "REV Robotics", 425, 60.0, 58.25, 19.05, 2.5, 8.0, 25.0,
                    50.8, 4, color, [0.90, 0.42, 0.10, 1]);
}
module frc_neo_mount_2d() { frc_motor_mount_2d(19.2, 50.8, 4, 5.08, 45); }

// REV NEO Vortex (REV-21-1652: 60mm OD x 79.7mm docked length, 445 g / 0.98 lb,
// 2.00" / 50.8mm #10-32 x4 bolt circle, 0.750" pilot, 1/2" hex output bore envelope)
module frc_motor_neo_vortex(color = [0.18, 0.19, 0.22, 1]) {
    _frc_motor_body("REV NEO Vortex", "REV-21-1652", "REV Robotics", 445, 60.0, 79.7, 19.05, 2.5,
                    12.7, 20.0, 50.8, 4, color, [0.90, 0.42, 0.10, 1]);
}
module frc_neo_vortex_mount_2d() { frc_motor_mount_2d(19.2, 50.8, 4, 5.08, 45); }

// REV NEO 550 (REV-21-1651: 36mm OD x 44.5mm long, 142 g / 0.313 lb,
// 25mm M3 x2 bolt circle, 13mm pilot, 3.175mm x 7mm shaft)
module frc_motor_neo_550(color = [0.22, 0.24, 0.27, 1]) {
    _frc_motor_body("REV NEO 550", "REV-21-1651", "REV Robotics", 142, 36.0, 44.5, 13.0, 1.6, 3.175,
                    7.0, 25.0, 2, color, [0.90, 0.42, 0.10, 1]);
}
module frc_neo_550_mount_2d() { frc_motor_mount_2d(13.2, 25.0, 2, 3.4, 0); }

// REV NEO 2.0 (REV-21-1653: 49.3mm OD x 48.0mm long, 364 g / 0.80 lb,
// 2.00" / 50.8mm #10-32 x4 bolt circle, 0.750" pilot, 8mm x 31.5mm 15T spline shaft)
module frc_motor_neo2(color = [0.18, 0.20, 0.23, 1]) {
    _frc_motor_body("REV NEO 2.0", "REV-21-1653", "REV Robotics", 364, 49.3, 48.0, 19.05, 2.5,
                    8.0, 31.5, 50.8, 4, color, [0.90, 0.42, 0.10, 1]);
}
module frc_neo2_mount_2d() { frc_motor_mount_2d(19.2, 50.8, 4, 5.08, 45); }

// 2.5" CIM Brushed Motor (am-0255: 63.5mm OD x 109.5mm long, 1279 g / 2.82 lb,
// 2.00" / 50.8mm #10-32 x4 bolt circle, 0.750" x 0.11" pilot, 8mm x 34.0mm keyed shaft)
module frc_motor_cim(color = [0.24, 0.25, 0.27, 1]) {
    _frc_motor_body("CIM Motor", "am-0255", "AndyMark", 1279, 63.5, 109.5, 19.05, 2.8,
                    8.0, 34.0, 50.8, 4, color, [0.16, 0.16, 0.18, 1]);
}
module frc_cim_mount_2d() { frc_motor_mount_2d(19.2, 50.8, 4, 5.08, 45); }

// 2.5" MiniCIM Brushed Motor (217-3371: 63.5mm OD x 85.0mm long, 980 g / 2.16 lb,
// 2.00" / 50.8mm #10-32 x4 bolt circle, 0.750" x 0.11" pilot, 8mm x 34.0mm keyed shaft)
module frc_motor_minicim(color = [0.24, 0.25, 0.27, 1]) {
    _frc_motor_body("MiniCIM Motor", "217-3371", "VEXpro", 980, 63.5, 85.0, 19.05, 2.8,
                    8.0, 34.0, 50.8, 4, color, [0.35, 0.18, 0.18, 1]);
}
module frc_minicim_mount_2d() { frc_motor_mount_2d(19.2, 50.8, 4, 5.08, 45); }

// 775pro / 775 RedLine Brushed Motor (217-4347 / am-3775a: 44.3mm OD x 66.7mm long, 363 g / 0.80 lb,
// 29.0mm M4 x2 bolt circle, 17.5mm x 1.8mm pilot, 5.0mm x 14.5mm shaft)
module frc_motor_775pro(color = [0.26, 0.27, 0.30, 1]) {
    _frc_motor_body("775pro Motor", "217-4347", "VEXpro/AndyMark", 363, 44.3, 66.7, 17.5, 1.8,
                    5.0, 14.5, 29.0, 2, color, [0.75, 0.18, 0.18, 1]);
}
module frc_motor_redline(color = [0.72, 0.14, 0.14, 1]) { frc_motor_775pro(color); }
module frc_775_mount_2d() { frc_motor_mount_2d(17.7, 29.0, 2, 4.5, 0); }

// Standard Smart / Hobby Servo (REV-41-1097 / Hitec HS-322HD: 40.4 x 20.0 x 38.0 mm case,
// mounting ears at Z = 27.5 mm spanning 54.5 mm, output boss + horn rotated by horn_angle_deg, 55 g)
module frc_servo_standard(horn_angle_deg = 0, color = [0.16, 0.17, 0.19, 1]) {
    part("Standard Servo", material = "abs", process = "cots", mass_g = 55,
         part_number = "REV-41-1097", vendor = "REV/Hitec", color = color) {
        color(color) {
            // Case seated on Z = 0
            translate([-10.0, -10.0, 0])
                cube([40.4, 20.0, 38.0]);
            // Side mounting ears spanning 54.5 mm along X
            translate([-17.05, -10.0, 27.5])
                cube([54.5, 20.0, 2.5]);
        }
        // Output shaft boss aligned at [0, 0]
        color([0.32, 0.34, 0.38, 1])
            translate([0, 0, 37.9])
                cylinder(h = 4.6, d = 12.0, $fn = 24);
        // Rotating servo horn
        color([0.92, 0.92, 0.94, 1])
            translate([0, 0, 42.4])
                rotate([0, 0, horn_angle_deg])
                    linear_extrude(height = 2.6, convexity = 4)
                        hull() {
                            circle(d = 10.0, $fn = 20);
                            translate([22.0, 0]) circle(d = 6.0, $fn = 16);
                        }
    }
}

// Micro Servo (SG90: 22.5 x 12.0 x 22.8 mm case, 32.2 mm ear span, output horn, 9 g)
module frc_servo_micro(horn_angle_deg = 0, color = [0.14, 0.38, 0.78, 0.92]) {
    part("SG90 Micro Servo", material = "abs", process = "cots", mass_g = 9,
         part_number = "SG90", vendor = "TowerPro", color = color) {
        color(color) {
            translate([-6.0, -6.0, 0])
                cube([22.5, 12.0, 22.8]);
            translate([-10.85, -6.0, 16.0])
                cube([32.2, 12.0, 2.2]);
        }
        color([0.92, 0.92, 0.94, 1]) {
            translate([0, 0, 22.7])
                cylinder(h = 4.0, d = 11.6, $fn = 20);
            translate([0, 0, 26.6])
                rotate([0, 0, horn_angle_deg])
                    linear_extrude(height = 1.8, convexity = 4)
                        hull() {
                            circle(d = 7.2, $fn = 16);
                            translate([14.0, 0]) circle(d = 4.0, $fn = 14);
                        }
        }
    }
}
