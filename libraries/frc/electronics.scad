// FRC Control System Electronics & Battery Envelopes (origin at center of mounting footprint Z = 0)
// Dimensions and masses match official NI, REV Robotics, AndyMark/MK, CTRE, and Limelight datasheets.
use <units.scad>
use <patterns.scad>

// NI roboRIO 2.0 (146 x 143 x 35 mm, 335 g / 11.82 oz)
module frc_roborio2() {
    part("NI roboRIO 2.0", material = "abs", process = "cots", mass_g = 335, part_number = "NI-roboRIO-2",
         vendor = "NI/FIRST", color = [0.16, 0.16, 0.18, 1])
    color([0.16, 0.16, 0.18, 1])
    translate([0, 0, 17.5])
    linear_extrude(height = 35, center = true, convexity = 4)
        frc_rounded_rect_2d(146, 143, r = 6, center = true);
}

// REV Power Distribution Hub (REV-11-1850: 225.4 x 111.1 x 39.7 mm, 517 g / 1.14 lb)
module frc_rev_pdh() {
    part("REV PDH", material = "abs", process = "cots", mass_g = 517, part_number = "REV-11-1850",
         vendor = "REV Robotics", color = [0.14, 0.14, 0.16, 1])
    color([0.14, 0.14, 0.16, 1])
    translate([0, 0, 19.85])
    linear_extrude(height = 39.7, center = true, convexity = 4)
        frc_rounded_rect_2d(225.4, 111.1, r = 5, center = true);
}

// Standard FRC 12V 18Ah SLA Battery (MK ES17-12: 181 x 76.2 x 167 mm, ~13 lb / 5897 g)
module frc_battery() {
    part("FRC 12V 18Ah Battery", material = "abs", process = "cots", mass_g = 5897,
         part_number = "MK-ES17-12", vendor = "AndyMark", color = [0.14, 0.14, 0.15, 1]) {
        color([0.14, 0.14, 0.15, 1])
        translate([-90.5, -38.1, 0])
            cube([181, 76.2, 162]);
        color([0.85, 0.12, 0.12, 1])
        translate([-75, -10, 161.9])
            cube([18, 20, 5.1]);
        color([0.10, 0.10, 0.10, 1])
        translate([57, -10, 161.9])
            cube([18, 20, 5.1]);
    }
}

// Backward-compatible alias
module frc_frc_battery() { frc_battery(); }

// REV SPARK MAX Motor Controller (REV-11-2158: 70.0 x 35.0 x 25.5 mm, 113 g / 0.25 lb)
module frc_spark_max() {
    part("REV SPARK MAX", material = "6061-Al", process = "cots", mass_g = 113, part_number = "REV-11-2158",
         vendor = "REV Robotics", color = [0.18, 0.18, 0.20, 1])
    color([0.18, 0.18, 0.20, 1])
    translate([0, 0, 12.75])
    linear_extrude(height = 25.5, center = true, convexity = 4)
        frc_rounded_rect_2d(70.0, 35.0, r = 3, center = true);
}

// REV SPARK Flex Motor Controller (REV-11-2159: dockable 60mm form factor, 28.2mm thick,
// 16.5mm center through-bore, ~130 g with wires & hardware)
module frc_spark_flex() {
    part("REV SPARK Flex", material = "6061-Al", process = "cots", mass_g = 130, part_number = "REV-11-2159",
         vendor = "REV Robotics", color = [0.22, 0.22, 0.24, 1])
    color([0.22, 0.22, 0.24, 1])
    translate([0, 0, 14.1])
    linear_extrude(height = 28.2, center = true, convexity = 6)
        difference() {
            frc_rounded_rect_2d(60.0, 47.7, r = 12, center = true);
            circle(d = 16.5, $fn = 36);
        }
}

// CTRE Pigeon 2.0 IMU (45.0 x 45.0 x 13.0 mm, 30 g / 1.07 oz)
module frc_pigeon2() {
    part("CTRE Pigeon 2.0", material = "abs", process = "cots", mass_g = 30, part_number = "21-737785",
         vendor = "CTRE", color = [0.12, 0.48, 0.24, 1])
    color([0.12, 0.48, 0.24, 1])
    translate([0, 0, 6.5])
    linear_extrude(height = 13.0, center = true, convexity = 4)
        frc_rounded_rect_2d(45.0, 45.0, r = 4, center = true);
}

// CTRE CANivore USB-to-CAN FD (55.1 x 39.4 x 19.3 mm, 33 g / 1.16 oz)
module frc_canivore() {
    part("CTRE CANivore", material = "6061-Al", process = "cots", mass_g = 33, part_number = "21-832325",
         vendor = "CTRE", color = [0.16, 0.16, 0.18, 1])
    color([0.16, 0.16, 0.18, 1])
    translate([0, 0, 9.65])
    linear_extrude(height = 19.3, center = true, convexity = 4)
        frc_rounded_rect_2d(55.1, 39.4, r = 3, center = true);
}

// Limelight 3 Vision Camera (80.6 x 49.0 x 29.5 mm, 77 g / 0.17 lb)
module frc_limelight() {
    part("Limelight 3", material = "6061-Al", process = "cots", mass_g = 77, part_number = "LL3",
         vendor = "Limelight", color = [0.14, 0.14, 0.16, 1]) {
        color([0.14, 0.14, 0.16, 1])
        translate([0, 0, 14.75])
        linear_extrude(height = 29.5, center = true, convexity = 4)
            frc_rounded_rect_2d(80.6, 49.0, r = 4, center = true);
        color([0.10, 0.72, 0.25, 1])
        translate([0, -24.4, 14.75])
            rotate([90, 0, 0])
                cylinder(h = 4.1, d = 22.0, $fn = 24);
    }
}

module frc_limelight3() { frc_limelight(); }

// Limelight 4 Vision Camera (95.7 x 95.7 x 22.3 mm, 136 g / 0.30 lb)
module frc_limelight4() {
    part("Limelight 4", material = "6061-Al", process = "cots", mass_g = 136, part_number = "LL4",
         vendor = "Limelight", color = [0.14, 0.14, 0.16, 1]) {
        color([0.14, 0.14, 0.16, 1])
        translate([0, 0, 11.15])
        linear_extrude(height = 22.3, center = true, convexity = 4)
            frc_rounded_rect_2d(95.7, 95.7, r = 5, center = true);
        color([0.10, 0.72, 0.25, 1])
        translate([0, -47.75, 11.15])
            rotate([90, 0, 0])
                cylinder(h = 3.5, d = 22.0, $fn = 24);
    }
}
