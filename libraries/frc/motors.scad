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
