// FRC Fasteners (#10-32, 1/4-20, Nylock Nuts, Blind Rivets)
// Head seat at Z = 0, shank extruded along +Z (threads), head extruded along -Z.
use <units.scad>

module _frc_bolt_base(name, head_d, head_h, shank_d, length_mm, mass_g, domed = false) {
    part(name, material = "stainless", process = "cots", mass_g = mass_g,
         color = [0.78, 0.78, 0.80, 1], exclude_from_collision = true)
    color([0.78, 0.78, 0.80, 1]) {
        cylinder(h = length_mm, d = shank_d, $fn = 20);
        if (domed) {
            translate([0, 0, -head_h])
                cylinder(h = head_h + 0.05, d1 = head_d * 0.75, d2 = head_d, $fn = 24);
        } else {
            translate([0, 0, -head_h])
                cylinder(h = head_h + 0.05, d = head_d, $fn = 24);
        }
    }
}

module frc_shcs_10_32(length_in = 0.75) {
    _frc_bolt_base(str("#10-32 SHCS x ", length_in, "in"), 7.92, 4.83, 4.826, length_in * 25.4, 4.5, false);
}

module frc_bhcs_10_32(length_in = 0.5) {
    _frc_bolt_base(str("#10-32 BHCS x ", length_in, "in"), 9.17, 2.57, 4.826, length_in * 25.4, 3.5, true);
}

module frc_shcs_1_4_20(length_in = 1.0) {
    _frc_bolt_base(str("1/4-20 SHCS x ", length_in, "in"), 9.53, 6.35, 6.35, length_in * 25.4, 9.0, false);
}

module frc_nylock_10_32(color = [0.76, 0.78, 0.80, 1]) {
    part("#10-32 Nylock Nut", material = "stainless", process = "cots", mass_g = 2.5,
         color = color, exclude_from_collision = true)
    color(color)
    linear_extrude(height = 6.2, convexity = 4)
        difference() {
            circle(d = 9.525 / cos(30), $fn = 6);
            circle(d = 4.2, $fn = 20);
        }
}

module frc_nylock_1_4_20(color = [0.76, 0.78, 0.80, 1]) {
    part("1/4-20 Nylock Nut", material = "stainless", process = "cots", mass_g = 4.2,
         color = color, exclude_from_collision = true)
    color(color)
    linear_extrude(height = 8.0, convexity = 4)
        difference() {
            circle(d = 11.11 / cos(30), $fn = 6);
            circle(d = 5.6, $fn = 20);
        }
}

module frc_blind_rivet(dia_in = 0.1875, grip_max_in = 0.25) {
    shank_d = dia_in * 25.4;
    head_d = shank_d * 2.0;
    len_mm = (grip_max_in + 0.25) * 25.4;
    part(str(dia_in, "in Blind Rivet"), material = "5052-Al", process = "cots", mass_g = 1.2,
         color = [0.75, 0.77, 0.79, 1], exclude_from_collision = true)
    color([0.75, 0.77, 0.79, 1]) {
        cylinder(h = len_mm, d = shank_d, $fn = 16);
        translate([0, 0, -1.6])
            cylinder(h = 1.65, d = head_d, $fn = 20);
    }
}
