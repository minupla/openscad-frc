// FRC Complete Swerve Drive Modules (Steering Axis at [0, 0], Frame-Bottom Datum at Z = 0)
// Dimensions and masses match official REV Robotics and Swerve Drive Specialties (SDS) datasheets.
use <units.scad>
use <patterns.scad>

// Internal wheel sub-solid (axis along X, centered at origin)
module _frc_swerve_wheel(od_mm, width_mm, hub_color = [0.76, 0.78, 0.80, 1]) {
    color([0.15, 0.15, 0.17, 1])
        rotate([0, 90, 0])
            cylinder(h = width_mm, d = od_mm, center = true, $fn = 48);
    color(hub_color)
        rotate([0, 90, 0])
            cylinder(h = width_mm + 0.4, d = od_mm * 0.56, center = true, $fn = 36);
}

// REV Robotics 3in MAXSwerve Module (REV-21-3005)
// Body: 100.5 x 100.5 mm, mounting tab flange: 133.1 x 133.1 mm, 3" x 1.25" wheel
// Total height with NEO: 171.5 mm, mass: 1720 g (with motors) / 1153 g (module only)
module frc_swerve_maxswerve_3in(wheel_angle_deg = 0, include_motors = true) {
    mass_g = include_motors ? 1720 : 1153;
    part("REV 3in MAXSwerve", material = "6061-Al", process = "cots", mass_g = mass_g,
         part_number = "REV-21-3005", vendor = "REV Robotics", color = [0.22, 0.23, 0.26, 1]) {
        // Main top deck seated at Z = 0 (frame bottom)
        color([0.22, 0.23, 0.26, 1]) {
            translate([0, 0, -6.0])
                linear_extrude(height = 12.0, convexity = 6)
                    frc_rounded_rect_2d(100.5, 100.5, r = 10.0, center = true);
            // Corner mounting tabs (133.1 x 133.1 outer envelope)
            translate([0, 0, -0.05])
                linear_extrude(height = 6.05, convexity = 6)
                    frc_rounded_rect_2d(133.1, 133.1, r = 12.0, center = true);
        }
        // Steering fork & wheel assembly extending below frame bottom
        rotate([0, 0, wheel_angle_deg]) {
            color([0.30, 0.32, 0.35, 1]) {
                translate([-24.0, -18.0, -52.0])
                    cube([48.0, 36.0, 46.5]);
                translate([0, 0, -45.0])
                    cylinder(h = 40.0, d = 68.0, $fn = 36);
            }
            translate([0, 0, -52.0])
                _frc_swerve_wheel(76.2, 31.75, [0.90, 0.42, 0.10, 1]);
        }
        if (include_motors) {
            // Drive NEO (seated flush on top deck Z = 5.9)
            color([0.18, 0.19, 0.22, 1])
                translate([44.0, 0, 5.9])
                    cylinder(h = 58.25, d = 60.0, $fn = 36);
            // Steering NEO 550
            color([0.90, 0.42, 0.10, 1])
                translate([-34.0, 32.0, 5.9])
                    cylinder(h = 44.5, d = 36.0, $fn = 28);
            // Top steering encoder cap
            color([0.14, 0.14, 0.16, 1])
                translate([0, 0, 5.9])
                    cylinder(h = 16.0, d = 52.0, $fn = 32);
        }
    }
}
module frc_maxswerve_mount_2d() {
    for (sx = [-1, 1], sy = [-1, 1]) {
        translate([sx * 57.15, sy * 44.45]) circle(d = 5.08, $fn = 20);
        translate([sx * 44.45, sy * 57.15]) circle(d = 5.08, $fn = 20);
    }
}

// Swerve Drive Specialties MK5n (MK5n-A or mirrored MK5n-B)
// Nylon housing footprint ~127.0 x 190.5 mm, 4" x 1.5" wheel, dual inverted Kraken-class motors
// Mass: 2676 g (5.9 lb with motors) / 1790 g (module only)
module frc_swerve_sds_mk5n(variant = "A", wheel_angle_deg = 0, include_motors = true) {
    mir = (variant == "B" || variant == "b") ? -1 : 1;
    mass_g = include_motors ? 2676 : 1790;
    part(str("SDS MK5n-", (mir > 0 ? "A" : "B")), material = "nylon", process = "cots",
         mass_g = mass_g, part_number = (mir > 0 ? "MK5n-A" : "MK5n-B"),
         vendor = "SDS", color = [0.18, 0.19, 0.21, 1]) {
        scale([mir, 1, 1]) {
            // Main enclosed housing seated around frame bottom Z = 0
            color([0.18, 0.19, 0.21, 1]) {
                translate([-24.0, 0, -4.0])
                    linear_extrude(height = 28.0, convexity = 6)
                        frc_rounded_rect_2d(172.0, 127.0, r = 14.0, center = true);
                // Center steering column boss
                translate([0, 0, -44.0])
                    cylinder(h = 40.5, d = 92.0, $fn = 40);
            }
            // Side flange lips
            color([0.28, 0.30, 0.34, 1])
                translate([-24.0, 0, -0.05])
                    linear_extrude(height = 10.05, convexity = 4)
                        frc_rounded_rect_2d(190.5, 127.0, r = 12.0, center = true);
            if (include_motors) {
                // Drive motor envelope (Kraken X60 class)
                color([0.14, 0.15, 0.17, 1])
                    translate([-68.0, -24.0, 23.9])
                        cylinder(h = 75.0, d = 60.0, $fn = 36);
                // Steer motor envelope (Kraken X44 class)
                color([0.10, 0.45, 0.22, 1])
                    translate([-68.0, 32.0, 23.9])
                        cylinder(h = 75.0, d = 44.0, $fn = 32);
                // CANcoder steering encoder cap
                color([0.22, 0.24, 0.26, 1])
                    translate([0, 0, 23.9])
                        cylinder(h = 14.0, d = 36.0, $fn = 24);
            }
        }
        // Rotating fork & 4" wheel
        rotate([0, 0, wheel_angle_deg]) {
            color([0.24, 0.26, 0.28, 1])
                translate([-26.0, -24.0, -68.0])
                    cube([52.0, 48.0, 40.0]);
            translate([0, 0, -68.0])
                _frc_swerve_wheel(101.6, 38.1, [0.85, 0.08, 0.10, 1]);
        }
    }
}
module frc_sds_mk5n_mount_2d() {
    for (ix = [-6, -4, -2, 0, 2, 4]) {
        translate([ix * 12.7, -50.8]) circle(d = 5.08, $fn = 18);
        translate([ix * 12.7,  50.8]) circle(d = 5.08, $fn = 18);
    }
}

// Swerve Drive Specialties MK4i (inverted corner-biased billet housing, 4" x 1.5" wheel)
// Mass: 2720 g (6.0 lb with motors) / 1680 g (module only)
module frc_swerve_sds_mk4i(wheel_angle_deg = 0, include_motors = true) {
    mass_g = include_motors ? 2720 : 1680;
    part("SDS MK4i", material = "6061-Al", process = "cots", mass_g = mass_g,
         part_number = "MK4i", vendor = "SDS", color = [0.22, 0.23, 0.26, 1]) {
        color([0.22, 0.23, 0.26, 1]) {
            translate([0, 0, -10.0])
                linear_extrude(height = 36.0, convexity = 6)
                    frc_rounded_rect_2d(108.0, 108.0, r = 10.0, center = true);
            translate([0, 0, -44.0])
                cylinder(h = 34.5, d = 96.0, $fn = 40);
        }
        if (include_motors) {
            color([0.14, 0.15, 0.17, 1]) {
                translate([-36.0, -32.0, 25.9])
                    cylinder(h = 75.0, d = 60.0, $fn = 36);
                translate([36.0, -32.0, 25.9])
                    cylinder(h = 75.0, d = 60.0, $fn = 36);
            }
            color([0.10, 0.45, 0.22, 1])
                translate([0, 0, 25.9])
                    cylinder(h = 14.0, d = 36.0, $fn = 24);
        }
        rotate([0, 0, wheel_angle_deg]) {
            color([0.28, 0.30, 0.33, 1])
                translate([-28.0, -24.0, -68.0])
                    cube([56.0, 48.0, 40.0]);
            translate([0, 0, -68.0])
                _frc_swerve_wheel(101.6, 38.1, [0.76, 0.78, 0.80, 1]);
        }
    }
}
module frc_sds_mk4i_mount_2d() {
    for (sx = [-1, 1], sy = [-1, 1]) {
        translate([sx * 44.45, sy * 44.45]) circle(d = 5.08, $fn = 20);
    }
}
