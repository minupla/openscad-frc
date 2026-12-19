// FRC Control System Electronics & Battery Envelopes (origin at center of mounting footprint Z = 0)
use <units.scad>
use <patterns.scad>

// NI roboRIO 2.0 (143 x 146 x 35 mm, 295 g)
module frc_roborio2() {
    part("NI roboRIO 2.0", material = "abs", process = "cots", mass_g = 295, part_number = "NI-roboRIO-2",
         vendor = "NI/FIRST", color = [0.16, 0.16, 0.18, 1])
    color([0.16, 0.16, 0.18, 1])
    translate([0, 0, 17.5])
    linear_extrude(height = 35, center = true, convexity = 4)
        frc_rounded_rect_2d(143, 146, r = 6, center = true);
}

// REV Power Distribution Hub (225.4 x 111.1 x 39.7 mm, 517 g)
module frc_rev_pdh() {
    part("REV PDH", material = "abs", process = "cots", mass_g = 517, part_number = "REV-11-1850",
         vendor = "REV Robotics", color = [0.14, 0.14, 0.16, 1])
    color([0.14, 0.14, 0.16, 1])
    translate([0, 0, 19.85])
    linear_extrude(height = 39.7, center = true, convexity = 4)
        frc_rounded_rect_2d(225.4, 111.1, r = 5, center = true);
}

// Standard FRC 12V 18Ah SLA Battery (181 x 77 x 167 mm, ~13 lb = 5897 g)
module frc_battery() {
    part("FRC 12V 18Ah Battery", material = "abs", process = "cots", mass_g = 5897,
         part_number = "MK-ES17-12", vendor = "AndyMark", color = [0.14, 0.14, 0.15, 1]) {
        color([0.14, 0.14, 0.15, 1])
        translate([-90.5, -38.5, 0])
            cube([181, 77, 162]);
        color([0.85, 0.12, 0.12, 1])
        translate([-75, -10, 161.9])
            cube([18, 20, 6]);
        color([0.10, 0.10, 0.10, 1])
        translate([57, -10, 161.9])
            cube([18, 20, 6]);
    }
}

// Backward-compatible alias
module frc_frc_battery() { frc_battery(); }

// REV SPARK MAX Motor Controller (66.5 x 31.8 x 22.8 mm, 113 g)
module frc_spark_max() {
    part("REV SPARK MAX", material = "6061-Al", process = "cots", mass_g = 113, part_number = "REV-11-2158",
         vendor = "REV Robotics", color = [0.18, 0.18, 0.20, 1])
    color([0.18, 0.18, 0.20, 1])
    translate([0, 0, 11.4])
    linear_extrude(height = 22.8, center = true, convexity = 4)
        frc_rounded_rect_2d(66.5, 31.8, r = 3, center = true);
}

// REV SPARK Flex (66.5 x 31.8 x 19 mm, 88 g)
module frc_spark_flex() {
    part("REV SPARK Flex", material = "6061-Al", process = "cots", mass_g = 88, part_number = "REV-11-2159",
         vendor = "REV Robotics", color = [0.22, 0.22, 0.24, 1])
    color([0.22, 0.22, 0.24, 1])
    translate([0, 0, 9.5])
    linear_extrude(height = 19.0, center = true, convexity = 4)
        frc_rounded_rect_2d(66.5, 31.8, r = 3, center = true);
}

// CTRE Pigeon 2.0 IMU (44 x 44 x 12 mm, 23 g)
module frc_pigeon2() {
    part("CTRE Pigeon 2.0", material = "abs", process = "cots", mass_g = 23, part_number = "21-737785",
         vendor = "CTRE", color = [0.12, 0.48, 0.24, 1])
    color([0.12, 0.48, 0.24, 1])
    translate([0, 0, 6.0])
    linear_extrude(height = 12.0, center = true, convexity = 4)
        frc_rounded_rect_2d(44, 44, r = 4, center = true);
}

// CTRE CANivore USB-to-CAN FD (48 x 30 x 14 mm, 32 g)
module frc_canivore() {
    part("CTRE CANivore", material = "6061-Al", process = "cots", mass_g = 32, part_number = "21-832325",
         vendor = "CTRE", color = [0.16, 0.16, 0.18, 1])
    color([0.16, 0.16, 0.18, 1])
    translate([0, 0, 7.0])
    linear_extrude(height = 14.0, center = true, convexity = 4)
        frc_rounded_rect_2d(48, 30, r = 3, center = true);
}

// Limelight 3 / 4 Vision Camera (79 x 52 x 31 mm, 130 g)
module frc_limelight() {
    part("Limelight 3/4", material = "6061-Al", process = "cots", mass_g = 130, part_number = "LL3",
         vendor = "Limelight", color = [0.14, 0.14, 0.16, 1]) {
        color([0.14, 0.14, 0.16, 1])
        translate([0, 0, 15.5])
        linear_extrude(height = 31.0, center = true, convexity = 4)
            frc_rounded_rect_2d(79, 52, r = 4, center = true);
        color([0.10, 0.72, 0.25, 1])
        translate([0, -25.9, 15.5])
            rotate([90, 0, 0])
                cylinder(h = 4.1, d = 22.0, $fn = 24);
    }
}
