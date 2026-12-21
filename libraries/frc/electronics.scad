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

// Vivid-Hosting VH-109 FRC Radio (115.0 x 77.0 x 30.0 mm, 181 g / 0.40 lb)
module frc_vh109_radio() {
    part("VH-109 FRC Radio", material = "abs", process = "cots", mass_g = 181,
         part_number = "VH-109", vendor = "Vivid-Hosting/FIRST", color = [0.16, 0.17, 0.20, 1])
    color([0.16, 0.17, 0.20, 1])
    translate([0, 0, 15.0])
    linear_extrude(height = 30.0, center = true, convexity = 4)
        frc_rounded_rect_2d(115.0, 77.0, r = 5.0, center = true);
}

// Eaton Bussmann CB185-120 / am-0282 120A Main Circuit Breaker (73.7 x 48.3 x 42.7 mm, 104 g)
module frc_main_breaker_120a() {
    part("120A Main Circuit Breaker", material = "abs", process = "cots", mass_g = 104,
         part_number = "am-0282", vendor = "AndyMark/Eaton", color = [0.14, 0.14, 0.16, 1]) {
        color([0.14, 0.14, 0.16, 1])
            translate([-36.85, -24.15, 0])
                cube([73.7, 48.3, 35.0]);
        color([0.85, 0.14, 0.14, 1])
            translate([-14.0, -8.0, 34.9])
                cube([28.0, 16.0, 7.8]);
        color([0.78, 0.62, 0.26, 1])
            for (sx = [-20.0, 20.0]) {
                translate([sx, 0, 34.9])
                    cylinder(h = 10.0, d = 7.9, $fn = 20);
            }
    }
}

// Allen-Bradley 855PB Robot Signal Light (45 mm OD x 52 mm beacon + 22 mm stem, 40 g)
module frc_rsl() {
    part("Robot Signal Light (RSL)", material = "abs", process = "cots", mass_g = 40,
         part_number = "855PB-B12ME522", vendor = "Allen-Bradley", color = [0.95, 0.45, 0.05, 0.88]) {
        color([0.95, 0.45, 0.05, 0.88])
            cylinder(h = 52.0, d = 45.0, $fn = 36);
        color([0.15, 0.15, 0.17, 1])
            translate([0, 0, -20.0])
                cylinder(h = 20.1, d = 22.0, $fn = 28);
    }
}

// CTRE Power Distribution Panel 2.0 (CTR-24-806880: 233.9 x 103.9 x 43.2 mm w/ breakers, 544 g)
module frc_ctre_pdp2() {
    part("CTRE PDP 2.0", material = "abs", process = "cots", mass_g = 544,
         part_number = "CTR-24-806880", vendor = "CTRE", color = [0.14, 0.14, 0.16, 1])
    color([0.14, 0.14, 0.16, 1])
    translate([0, 0, 21.6])
    linear_extrude(height = 43.2, center = true, convexity = 4)
        frc_rounded_rect_2d(233.9, 103.9, r = 5.0, center = true);
}

// CTRE Legacy Power Distribution Panel (CTR-14-806880: 192.7 x 120.6 x 36.1 mm, 604 g)
module frc_ctre_pdp() {
    part("CTRE PDP", material = "abs", process = "cots", mass_g = 604,
         part_number = "CTR-14-806880", vendor = "CTRE", color = [0.16, 0.16, 0.18, 1])
    color([0.16, 0.16, 0.18, 1])
    translate([0, 0, 18.05])
    linear_extrude(height = 36.1, center = true, convexity = 4)
        frc_rounded_rect_2d(192.7, 120.6, r = 4.0, center = true);
}

// CTRE Voltage Regulator Module (CTR-14-868277: 56.4 x 51.6 x 19.9 mm, 51 g)
module frc_ctre_vrm() {
    part("CTRE VRM", material = "abs", process = "cots", mass_g = 51,
         part_number = "CTR-14-868277", vendor = "CTRE", color = [0.14, 0.42, 0.22, 1])
    color([0.14, 0.42, 0.22, 1])
    translate([0, 0, 9.95])
    linear_extrude(height = 19.9, center = true, convexity = 4)
        frc_rounded_rect_2d(56.4, 51.6, r = 3.0, center = true);
}

// CTRE Talon FXS Motor Controller (CTR-24-708883: 77.7 x 36.3 x 29.5 mm body, 113 g)
module frc_talon_fxs() {
    part("CTRE Talon FXS", material = "6061-Al", process = "cots", mass_g = 113,
         part_number = "CTR-24-708883", vendor = "CTRE", color = [0.14, 0.16, 0.18, 1])
    color([0.14, 0.16, 0.18, 1])
    translate([0, 0, 14.75])
    linear_extrude(height = 29.5, center = true, convexity = 4)
        frc_rounded_rect_2d(77.7, 36.3, r = 3.0, center = true);
}

// CTRE Talon SRX Motor Controller (217-8080: 69.9 x 30.2 x 24.4 mm, 104 g)
module frc_talon_srx() {
    part("CTRE Talon SRX", material = "6061-Al", process = "cots", mass_g = 104,
         part_number = "217-8080", vendor = "CTRE/VEXpro", color = [0.18, 0.20, 0.22, 1])
    color([0.18, 0.20, 0.22, 1])
    translate([0, 0, 12.2])
    linear_extrude(height = 24.4, center = true, convexity = 4)
        frc_rounded_rect_2d(69.9, 30.2, r = 2.5, center = true);
}

// CTRE Victor SPX Motor Controller (217-9191: 63.5 x 29.5 x 19.5 mm, 55 g)
module frc_victor_spx() {
    part("CTRE Victor SPX", material = "abs", process = "cots", mass_g = 55,
         part_number = "217-9191", vendor = "CTRE/VEXpro", color = [0.22, 0.22, 0.25, 1])
    color([0.22, 0.22, 0.25, 1])
    translate([0, 0, 9.75])
    linear_extrude(height = 19.5, center = true, convexity = 4)
        frc_rounded_rect_2d(63.5, 29.5, r = 2.5, center = true);
}

// REV Through Bore Encoder (REV-11-1271: 61.1 x 50.8 x 14.5 mm w/ hex bore, 23 g)
module frc_rev_through_bore_encoder(bore_in = 0.5) {
    af = bore_in * 25.4 + 0.15;
    part("REV Through Bore Encoder", material = "abs", process = "cots", mass_g = 23,
         part_number = "REV-11-1271", vendor = "REV Robotics", color = [0.16, 0.16, 0.18, 1])
    color([0.16, 0.16, 0.18, 1])
    linear_extrude(height = 14.5, convexity = 6)
        difference() {
            frc_rounded_rect_2d(61.1, 50.8, r = 12.0, center = true);
            circle(d = af / cos(30), $fn = 6);
        }
}

// CTRE CANcoder Magnetic Absolute Encoder Housing (26-676768: 34.3 x 34.3 x 13.5 mm, 18 g)
module frc_cancoder() {
    part("CTRE CANcoder", material = "abs", process = "cots", mass_g = 18,
         part_number = "26-676768", vendor = "CTRE", color = [0.12, 0.48, 0.24, 1])
    color([0.12, 0.48, 0.24, 1])
    translate([0, 0, 6.75])
    linear_extrude(height = 13.5, center = true, convexity = 4)
        frc_rounded_rect_2d(34.3, 34.3, r = 4.0, center = true);
}

// SPDT Micro Limit Switch (27.8 x 10.3 x 15.9 mm body + optional paddle lever, 7 g)
module frc_micro_limit_switch(lever = true) {
    part("Micro Limit Switch", material = "abs", process = "cots", mass_g = 7,
         vendor = "Generic", color = [0.15, 0.15, 0.17, 1]) {
        color([0.15, 0.15, 0.17, 1])
            translate([-13.9, -5.15, 0])
                cube([27.8, 10.3, 15.9]);
        if (lever) {
            color([0.82, 0.84, 0.86, 1])
                translate([-11.0, -2.0, 15.8])
                    rotate([0, -12, 0])
                        cube([26.0, 4.0, 0.8]);
        }
    }
}

// Time-of-Flight (ToF) Optical Distance Sensor (VL53L0X / CANrange envelope: 35 x 20 x 12 mm, 12 g)
module frc_tof_sensor() {
    part("ToF Distance Sensor", material = "abs", process = "cots", mass_g = 12,
         part_number = "VL53L0X/CANrange", vendor = "ST/CTRE", color = [0.18, 0.24, 0.34, 1]) {
        color([0.18, 0.24, 0.34, 1])
            translate([-17.5, -10.0, 0])
                cube([35.0, 20.0, 12.0]);
        color([0.08, 0.08, 0.10, 1])
            translate([0, -4.0, 11.9])
                cylinder(h = 1.5, d = 6.0, $fn = 20);
    }
}

// Raspberry Pi 4 Model B (85.0 x 56.0 x 17.0 mm envelope, 46 g)
module frc_raspberry_pi4() {
    part("Raspberry Pi 4B", material = "abs", process = "cots", mass_g = 46,
         part_number = "RPi4B", vendor = "Raspberry Pi", color = [0.12, 0.50, 0.22, 1]) {
        color([0.12, 0.50, 0.22, 1])
            translate([0, 0, 0.8])
                linear_extrude(height = 1.6, center = true, convexity = 4)
                    frc_rounded_rect_2d(85.0, 56.0, r = 3.0, center = true);
        // Stacked USB & Ethernet connector envelope on +X edge
        color([0.74, 0.76, 0.79, 1])
            translate([24.0, -25.0, 1.5])
                cube([18.5, 50.0, 15.5]);
    }
}

// Raspberry Pi Camera Module (25.0 x 24.0 x 11.5 mm, 9 g)
module frc_rpi_camera_module() {
    part("RPi Camera Module", material = "abs", process = "cots", mass_g = 9,
         part_number = "RPi-Cam-v2", vendor = "Raspberry Pi", color = [0.12, 0.50, 0.22, 1]) {
        color([0.12, 0.50, 0.22, 1])
            translate([-12.5, -12.0, 0])
                cube([25.0, 24.0, 1.6]);
        color([0.14, 0.14, 0.16, 1])
            translate([0, 0, 1.5])
                cylinder(h = 10.0, d = 14.0, $fn = 24);
    }
}

// NVIDIA Jetson Orin Nano Developer Kit (100.0 x 79.0 x 31.0 mm, 176 g)
module frc_jetson_orin_nano() {
    part("Jetson Orin Nano DevKit", material = "6061-Al", process = "cots", mass_g = 176,
         part_number = "Orin-Nano-DK", vendor = "NVIDIA", color = [0.14, 0.15, 0.17, 1]) {
        color([0.12, 0.42, 0.24, 1])
            translate([0, 0, 1.0])
                linear_extrude(height = 2.0, center = true, convexity = 4)
                    frc_rounded_rect_2d(100.0, 79.0, r = 3.0, center = true);
        color([0.18, 0.19, 0.22, 1])
            translate([-34.0, -30.0, 1.9])
                cube([68.0, 60.0, 29.1]);
    }
}
