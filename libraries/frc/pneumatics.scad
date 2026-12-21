// FRC Pneumatics: Hubs, Compressor, Air Tank & Double-Acting Cylinders
// Dimensions and masses match official REV Robotics, CTRE, VIAIR, Clippard, and VEXpro datasheets.
use <units.scad>
use <patterns.scad>

// REV Robotics Pneumatic Hub (REV-11-1852: 111.1 x 47.6 x 19.1 mm, 74 g / 0.16 lb)
module frc_rev_ph() {
    part("REV Pneumatic Hub", material = "abs", process = "cots", mass_g = 74,
         part_number = "REV-11-1852", vendor = "REV Robotics", color = [0.16, 0.16, 0.18, 1])
    color([0.16, 0.16, 0.18, 1])
    translate([0, 0, 9.55])
    linear_extrude(height = 19.1, center = true, convexity = 4)
        frc_rounded_rect_2d(111.1, 47.6, r = 4.0, center = true);
}

// CTRE Pneumatics Control Module (CTR-14-806777: 69.1 x 56.9 x 19.7 mm, 62 g / 2.2 oz)
module frc_ctre_pcm() {
    part("CTRE PCM", material = "abs", process = "cots", mass_g = 62,
         part_number = "CTR-14-806777", vendor = "CTRE", color = [0.14, 0.42, 0.22, 1])
    color([0.14, 0.42, 0.22, 1])
    translate([0, 0, 9.85])
    linear_extrude(height = 19.7, center = true, convexity = 4)
        frc_rounded_rect_2d(69.1, 56.9, r = 3.5, center = true);
}

// VIAIR 90C 12V Air Compressor (am-2005: 150.0 x 53.3 x 114.3 mm, 1089 g / 2.4 lb)
module frc_air_compressor() {
    part("VIAIR 90C Compressor", material = "6061-Al", process = "cots", mass_g = 1089,
         part_number = "am-2005", vendor = "VIAIR/AndyMark", color = [0.18, 0.18, 0.20, 1]) {
        // Mounting base plate seated at Z = 0
        color([0.18, 0.18, 0.20, 1])
            translate([-75.0, -26.65, 0])
                cube([150.0, 53.3, 12.0]);
        // Motor drum horizontal along X
        color([0.22, 0.23, 0.25, 1])
            translate([-68.0, 0, 48.0])
                rotate([0, 90, 0])
                    cylinder(h = 102.0, d = 52.0, $fn = 36);
        // Finned cylinder head extending up to Z = 114.3 mm
        color([0.74, 0.76, 0.79, 1])
            translate([16.0, -22.0, 32.0])
                cube([46.0, 44.0, 82.3]);
        // Connecting cradle column joining motor to base
        color([0.18, 0.18, 0.20, 1])
            translate([-52.0, -18.0, 11.9])
                cube([90.0, 36.0, 26.0]);
    }
}

// Clippard AVT-PP-35 Plastic Air Tank (am-2649: 63.5 mm OD x 311.2 mm long, 290 g / 0.64 lb)
// Horizontal along X, seated with bottom at Z = 0
module frc_air_tank() {
    part("Clippard Air Tank (574 mL)", material = "abs", process = "cots", mass_g = 290,
         part_number = "am-2649", vendor = "Clippard/AndyMark", color = [0.92, 0.92, 0.94, 0.95]) {
        color([0.92, 0.92, 0.94, 0.95])
            translate([-155.6, 0, 31.75])
                rotate([0, 90, 0])
                    cylinder(h = 311.2, d = 63.5, $fn = 40);
        // Molded end port collars
        color([0.75, 0.77, 0.80, 1]) {
            translate([-155.7, 0, 31.75])
                rotate([0, 90, 0])
                    cylinder(h = 10.0, d = 69.85, $fn = 40);
            translate([145.7, 0, 31.75])
                rotate([0, 90, 0])
                    cylinder(h = 10.0, d = 69.85, $fn = 40);
        }
    }
}

// Double-acting round pneumatic cylinder (rear pivot base at Z = 0, rod extends along +Z)
// extension: 0.0 (retracted) .. 1.0 (fully extended)
module frc_pneumatic_cylinder(bore_mm = 20.0, stroke_mm = 100.0, extension = 0.0, rod_d_mm = 8.0) {
    ext = min(1.0, max(0.0, extension));
    od = bore_mm + 3.0;
    body_h = stroke_mm + 26.0;
    mass_g = round(45 + bore_mm * 2.2 + stroke_mm * 0.95);
    part(str("Pneumatic Cylinder ", bore_mm, "x", stroke_mm, "mm"), material = "6061-Al",
         process = "cots", mass_g = mass_g, vendor = "Bimba/MAL", color = [0.78, 0.80, 0.83, 1]) {
        // Rear cap / pivot base
        color([0.22, 0.24, 0.28, 1])
            cylinder(h = 12.0, d = od + 2.0, $fn = 32);
        // Barrel
        color([0.78, 0.80, 0.83, 1])
            translate([0, 0, 11.9])
                cylinder(h = body_h - 23.8, d = od, $fn = 32);
        // Front cap
        color([0.22, 0.24, 0.28, 1])
            translate([0, 0, body_h - 12.0])
                cylinder(h = 12.0, d = od + 2.0, $fn = 32);
        // Extending piston rod
        color([0.90, 0.91, 0.93, 1])
            translate([0, 0, body_h - 0.1])
                cylinder(h = 14.0 + ext * stroke_mm, d = rod_d_mm, $fn = 24);
    }
}

// Fabco-Air / VEXpro Pancake Cylinder (217-2778: 3/4" bore x 1/2" stroke, 38.1 mm OD, 78 g)
module frc_pancake_cylinder(extension = 0.0) {
    ext = min(1.0, max(0.0, extension));
    part("Pancake Cylinder 3/4x1/2in", material = "6061-Al", process = "cots", mass_g = 78,
         part_number = "217-2778", vendor = "VEXpro/Fabco", color = [0.76, 0.78, 0.81, 1]) {
        color([0.76, 0.78, 0.81, 1])
            cylinder(h = 31.8, d = 38.1, $fn = 36);
        color([0.90, 0.91, 0.93, 1])
            translate([0, 0, 31.7])
                cylinder(h = 8.0 + ext * 12.7, d = 6.35, $fn = 20);
    }
}
