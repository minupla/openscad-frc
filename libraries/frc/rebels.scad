// Team 2702 Rebels Configurable Library Conventions (REB-0001..REB-0010, Palette & Bumper Helpers)
use <units.scad>
use <patterns.scad>
use <motion.scad>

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
