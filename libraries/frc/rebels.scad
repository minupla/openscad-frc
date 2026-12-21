// Team 2702 Rebels Configurable Library Conventions (REB-0001..REB-0010, Palette & Bumper Helpers)
use <units.scad>
use <patterns.scad>
use <motion.scad>
use <fasteners.scad>

REBELS_RED          = [0.85, 0.08, 0.10, 1.0];
REBELS_BLACK        = [0.10, 0.10, 0.12, 1.0];
REBELS_WHITE        = [0.96, 0.96, 0.98, 1.0];
REBELS_ALUMINUM     = [0.88, 0.90, 0.92, 1.0];
REBELS_POLYCARBONATE = [0.90, 0.94, 0.98, 0.32];

// REB-0001 Configurable Radial / Flanged Bearing
module reb_0001_bearing(bore_mm = 12.7, od_mm = 28.575, width_mm = 7.9375, hex_bore = true) {
    part(str("REB-0001 Bearing ", bore_mm, "x", od_mm), material = "stainless", process = "cots",
         part_number = "REB-0001", vendor = "Team 2702", color = REBELS_ALUMINUM)
    color(REBELS_ALUMINUM)
    linear_extrude(height = width_mm, convexity = 4)
        difference() {
            circle(d = od_mm, $fn = 48);
            if (hex_bore) {
                circle(d = bore_mm / cos(30), $fn = 6);
            } else {
                circle(d = bore_mm, $fn = 32);
            }
        }
}

// REB-0005 Configurable 0.500" Hex Spacer
module reb_0005_hex_spacer(length_in = 1.0, od_in = 0.75, color = REBELS_RED) {
    frc_hex_spacer(length_in = length_in, od_in = od_in, bore_in = 0.5, color = color,
                   name = str("REB-0005 ", length_in, "in Hex Spacer"));
}

// REB-0008 Configurable HTD-5M Timing Pulley
module reb_0008_htd5m_pulley(teeth = 24, width_mm = 15.0, bore_in = 0.5) {
    frc_htd5m_pulley(teeth = teeth, width_mm = width_mm, bore_in = bore_in, flanged = true,
                     color = REBELS_BLACK, name = str("REB-0008 ", teeth, "T HTD-5M Pulley"));
}

// REB-0010 Configurable 20DP Spur Gear
module reb_0010_gear_20dp(teeth = 36, face_width_in = 0.375, bore_in = 0.5) {
    frc_spur_gear_20dp(teeth = teeth, face_width_in = face_width_in, bore_in = bore_in,
                       color = REBELS_ALUMINUM, name = str("REB-0010 ", teeth, "T 20DP Gear"));
}

// Additional Team 2702 Rebels Configurable Library Helpers (REB-0002..REB-0020)
module reb_0002_hex_collar_375() {
    frc_hex_shaft_collar(bore_in = 0.375, color = REBELS_BLACK, name = "REB-0002 3/8in Hex Collar");
}
module reb_0003_hex_collar_500() {
    frc_hex_shaft_collar(bore_in = 0.5, color = REBELS_BLACK, name = "REB-0003 1/2in Hex Collar");
}
module reb_0004_hex_clip_spacer(length_in = 0.5) {
    frc_clip_spacer(length_in = length_in, bore_in = 0.5, hex_bore = true, color = REBELS_RED,
                    name = str("REB-0004 ", length_in, "in Hex Clip Spacer"));
}
module reb_0009_gt2_pulley(teeth = 24, width_mm = 9.0, bore_in = 0.5) {
    frc_gt2_3m_pulley(teeth = teeth, width_mm = width_mm, bore_in = bore_in, flanged = true,
                      color = REBELS_BLACK, name = str("REB-0009 ", teeth, "T GT2-3M Pulley"));
}
module reb_0011_round_spacer_10(length_in = 0.5) {
    frc_round_spacer(length_in = length_in, id_in = 0.201, od_in = 0.375, color = REBELS_RED,
                     name = str("REB-0011 ", length_in, "in #10 Spacer"));
}
module reb_0012_round_spacer_250(length_in = 0.5) {
    frc_round_spacer(length_in = length_in, id_in = 0.260, od_in = 0.500, color = REBELS_RED,
                     name = str("REB-0012 ", length_in, "in 1/4in Spacer"));
}
module reb_0014_sprocket_25(teeth = 16, bore_in = 0.5) {
    frc_sprocket_25(teeth = teeth, bore_type = "hex", bore_in = bore_in, color = REBELS_BLACK,
                    name = str("REB-0014 ", teeth, "T #25 Sprocket"));
}
module reb_0015_sprocket_35(teeth = 15, bore_in = 0.5) {
    frc_sprocket_35(teeth = teeth, bore_type = "hex", bore_in = bore_in, color = REBELS_BLACK,
                    name = str("REB-0015 ", teeth, "T #35 Sprocket"));
}
module reb_0016_heat_insert(thread = "#10-32") {
    frc_heat_set_insert(thread = thread);
}
module reb_0018_bearing_retainer(cantilevered = false) {
    part(cantilevered ? "REB-0019 Bearing Retainer (Cantilever)" : "REB-0018 Bearing Retainer",
         material = "6061-Al", process = "cnc", thickness = 3.175,
         part_number = cantilevered ? "REB-0019" : "REB-0018", vendor = "Team 2702",
         color = REBELS_RED)
    color(REBELS_RED)
    linear_extrude(height = 3.175, convexity = 6)
        difference() {
            circle(d = cantilevered ? 50.8 : 44.45, $fn = 40);
            circle(d = 24.5, $fn = 36);
            frc_bolt_circle_2d(bcd = 36.0, count = 4, d = 5.08, start_angle = 45, $fn = 18);
        }
}
module reb_0020_round_clip_spacer_375(length_in = 0.5) {
    frc_clip_spacer(length_in = length_in, bore_in = 0.375, hex_bore = false, color = REBELS_RED,
                    name = str("REB-0020 ", length_in, "in 3/8in Clip Spacer"));
}

// FRC Bumper Rail + Dual Pool Noodle + Fabric Wrap Segment (centered along X, 0..height along Z)
module frc_bumper_segment(length = 762, alliance = "red", name = "Bumper Segment") {
    bcol = alliance == "blue" ? [0.10, 0.28, 0.78, 1.0] : REBELS_RED;
    part(name, material = "foam", process = "cots", color = bcol) {
        // Plywood backing core (3/4" x 5")
        color([0.72, 0.56, 0.38, 1.0])
            translate([-length / 2, -19.05, 0])
                cube([length, 19.05, 127.0]);
        // Dual foam noodles + cordura cover outer envelope (2.5" x 5")
        color(bcol)
            translate([-length / 2, 0, 0])
                cube([length, 63.5, 127.0]);
    }
}
