// FRC Standard Brushless Motors & 2D Mounting Patterns
// All motors align with mounting face at Z = 0, body along -Z (or shaft along +Z).
use <units.scad>
use <patterns.scad>

// Generic 2D motor mount cutout (pilot bore + bolt circle)
module frc_motor_mount_2d(pilot_d = 19.2, bcd = 50.8, bolts = 4, bolt_d = 5.08, start_angle = 45) {
    circle(d = pilot_d, $fn = 36);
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
                cylinder(h = pilot_h, d = pilot_d, $fn = 36);
        }
        // Output shaft along +Z
        color([0.82, 0.84, 0.86, 1])
            cylinder(h = shaft_len, d = shaft_d, $fn = 24);
    }
}

// CTRE Kraken X60 (60mm OD x 72mm long, 2" / 50.8mm #10-32 x4 bolt circle, 19.05mm pilot, 10mm spline)
module frc_motor_kraken_x60(color = [0.16, 0.16, 0.18, 1]) {
    _frc_motor_body("Kraken X60", "21-244684", "WCP/CTRE", 568, 60.0, 72.0, 19.05, 2.0, 10.0, 22.0,
                    50.8, 4, color, [0.10, 0.45, 0.22, 1]);
}
module frc_kraken_x60_mount_2d() { frc_motor_mount_2d(19.2, 50.8, 4, 5.08, 45); }

// CTRE Kraken X44 (44mm OD x 56.4mm long, 1.375" / 34.925mm #10-32 x4 bolt circle, 19.05mm pilot)
module frc_motor_kraken_x44(color = [0.16, 0.16, 0.18, 1]) {
    _frc_motor_body("Kraken X44", "21-922293", "WCP/CTRE", 335, 44.0, 56.4, 19.05, 2.0, 8.0, 18.0,
                    34.925, 4, color, [0.10, 0.45, 0.22, 1]);
}
module frc_kraken_x44_mount_2d() { frc_motor_mount_2d(19.2, 34.925, 4, 5.08, 45); }

// VEX / CTRE Falcon 500 (60mm OD x 72mm long, 2" #10-32 x4 bolt circle)
module frc_motor_falcon_500(color = [0.14, 0.14, 0.16, 1]) {
    _frc_motor_body("Falcon 500", "217-6515", "VEXpro/CTRE", 544, 60.0, 72.0, 19.05, 2.0, 8.0, 22.0,
                    50.8, 4, color, [0.65, 0.15, 0.15, 1]);
}

// REV NEO Brushless Motor (60mm OD x 58mm long, 2" #10-32 bolt circle)
module frc_motor_neo(color = [0.22, 0.24, 0.27, 1]) {
    _frc_motor_body("REV NEO", "REV-21-1650", "REV Robotics", 426, 60.0, 58.0, 19.05, 2.0, 8.0, 25.0,
                    50.8, 6, color, [0.90, 0.42, 0.10, 1]);
}
module frc_neo_mount_2d() { frc_motor_mount_2d(19.2, 50.8, 6, 5.08, 30); }

// REV NEO Vortex (59.5mm OD x 79.7mm long with integrated VortexFlex/Spline, 445 g)
module frc_motor_neo_vortex(color = [0.18, 0.19, 0.22, 1]) {
    _frc_motor_body("REV NEO Vortex", "REV-21-1652", "REV Robotics", 445, 59.5, 79.7, 19.05, 2.0,
                    12.7, 20.0, 50.8, 4, color, [0.90, 0.42, 0.10, 1]);
}

// REV NEO 550 (36mm OD x 30.8mm long, 25mm M3 bolt circle)
module frc_motor_neo_550(color = [0.22, 0.24, 0.27, 1]) {
    _frc_motor_body("REV NEO 550", "REV-21-1651", "REV Robotics", 136, 36.0, 30.8, 13.0, 2.0, 3.175,
                    12.0, 25.0, 2, color, [0.90, 0.42, 0.10, 1]);
}
module frc_neo_550_mount_2d() { frc_motor_mount_2d(13.2, 25.0, 2, 3.4, 0); }
