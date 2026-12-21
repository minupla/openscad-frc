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

// Bolt circle pattern of #10-32 motor mounting screws seated on the +Z plate face (shanks along -Z)
module frc_motor_bolts(bcd = 50.8, bolts = 4, start_angle = 45, plate_t = 3.175,
                       length_in = 0.375, style = "bhcs") {
    for (i = [0 : bolts - 1]) {
        ang = start_angle + i * 360 / bolts;
        translate([bcd / 2 * cos(ang), bcd / 2 * sin(ang), plate_t])
            mirror([0, 0, 1])
                if (style == "shcs") frc_shcs_10_32(length_in);
                else frc_bhcs_10_32(length_in);
    }
}

// Flat-Head Cap Screws (FHCS), additional inch & metric bolts, locknuts
module frc_fhcs_10_32(length_in = 0.5) {
    _frc_bolt_base(str("#10-32 FHCS x ", length_in, "in"), 9.78, 2.95, 4.826,
                   length_in * 25.4, 3.2, true);
}
module frc_bhcs_1_4_20(length_in = 0.75) {
    _frc_bolt_base(str("1/4-20 BHCS x ", length_in, "in"), 11.10, 3.35, 6.35,
                   length_in * 25.4, 7.5, true);
}
module frc_fhcs_1_4_20(length_in = 0.75) {
    _frc_bolt_base(str("1/4-20 FHCS x ", length_in, "in"), 12.93, 4.09, 6.35,
                   length_in * 25.4, 7.0, true);
}
module frc_hex_bolt_3_8_16(length_in = 1.25) {
    part(str("3/8-16 Hex Bolt x ", length_in, "in"), material = "steel", process = "cots",
         mass_g = 26, color = [0.74, 0.76, 0.78, 1], exclude_from_collision = true)
    color([0.74, 0.76, 0.78, 1]) {
        cylinder(h = length_in * 25.4, d = 9.525, $fn = 24);
        translate([0, 0, -6.0])
            cylinder(h = 6.05, d = 14.29 / cos(30), $fn = 6);
    }
}
module frc_nylock_3_8_16(color = [0.76, 0.78, 0.80, 1]) {
    part("3/8-16 Nylock Nut", material = "stainless", process = "cots", mass_g = 9.5,
         color = color, exclude_from_collision = true)
    color(color)
    linear_extrude(height = 11.5, convexity = 4)
        difference() {
            circle(d = 14.29 / cos(30), $fn = 6);
            circle(d = 8.4, $fn = 24);
        }
}
module frc_shcs_m3(length_mm = 12) {
    _frc_bolt_base(str("M3 SHCS x ", length_mm, "mm"), 5.5, 3.0, 3.0, length_mm, 1.5, false);
}
module frc_bhcs_m3(length_mm = 8) {
    _frc_bolt_base(str("M3 BHCS x ", length_mm, "mm"), 5.7, 1.65, 3.0, length_mm, 1.2, true);
}
module frc_shcs_m4(length_mm = 14) {
    _frc_bolt_base(str("M4 SHCS x ", length_mm, "mm"), 7.0, 4.0, 4.0, length_mm, 2.8, false);
}
module frc_shoulder_bolt_3_8(shoulder_len_in = 1.5) {
    part(str("3/8in Shoulder Bolt x ", shoulder_len_in, "in"), material = "steel", process = "cots",
         mass_g = 38, color = [0.35, 0.37, 0.40, 1], exclude_from_collision = true)
    color([0.35, 0.37, 0.40, 1]) {
        cylinder(h = shoulder_len_in * 25.4, d = 9.525, $fn = 24);
        translate([0, 0, shoulder_len_in * 25.4 - 0.1])
            cylinder(h = 12.8, d = 7.94, $fn = 20);
        translate([0, 0, -6.35])
            cylinder(h = 6.4, d = 14.29, $fn = 24);
    }
}

// Washers, Round & Clip-On Spacers, Threaded Hex Standoffs
module frc_flat_washer(size = "1/4") {
    dims = size == "#10" ? [5.16, 11.11, 1.24] :
           size == "3/8" ? [10.31, 22.23, 1.65] :
           size == "1/2" ? [13.49, 26.97, 2.41] :
                           [7.14, 15.88, 1.65]; // "1/4"
    part(str(size, " Flat Washer"), material = "stainless", process = "cots", mass_g = 2.0,
         color = [0.78, 0.80, 0.82, 1], exclude_from_collision = true)
    color([0.78, 0.80, 0.82, 1])
    linear_extrude(height = dims[2], convexity = 4)
        difference() {
            circle(d = dims[1], $fn = 28);
            circle(d = dims[0], $fn = 24);
        }
}
module frc_round_spacer(length_in = 0.5, id_in = 0.201, od_in = 0.375,
                        color = [0.80, 0.82, 0.85, 1], name = "") {
    len_mm = length_in * 25.4;
    part_nm = name != "" ? name : str("Round Spacer ", length_in, "in");
    part(part_nm, material = "6061-Al", process = "cots", thickness = len_mm, color = color)
    color(color)
    linear_extrude(height = len_mm, convexity = 4)
        difference() {
            circle(d = od_in * 25.4, $fn = 28);
            circle(d = id_in * 25.4, $fn = 24);
        }
}
module frc_clip_spacer(length_in = 0.5, bore_in = 0.5, hex_bore = true,
                       color = [0.16, 0.16, 0.18, 1], name = "") {
    len_mm = length_in * 25.4;
    id_mm = bore_in * 25.4;
    od_mm = id_mm + 6.35;
    part_nm = name != "" ? name : str("Clip Spacer ", length_in, "in");
    part(part_nm, material = "pla", process = "3dp", thickness = len_mm, color = color)
    color(color)
    linear_extrude(height = len_mm, convexity = 6)
        difference() {
            circle(d = od_mm, $fn = 32);
            if (hex_bore) {
                circle(d = (id_mm + 0.15) / cos(30), $fn = 6);
            } else {
                circle(d = id_mm + 0.2, $fn = 24);
            }
            translate([0, -id_mm * 0.35])
                square([od_mm, id_mm * 0.70]);
        }
}
module frc_hex_standoff(length_in = 1.0, thread = "#10-32", od_in = 0.375) {
    len_mm = length_in * 25.4;
    bore_d = thread == "1/4-20" ? 5.1 : 4.0;
    part(str("Hex Standoff ", thread, " x ", length_in, "in"), material = "6061-Al",
         process = "cots", thickness = len_mm, color = [0.76, 0.78, 0.80, 1])
    color([0.76, 0.78, 0.80, 1])
    linear_extrude(height = len_mm, convexity = 4)
        difference() {
            circle(d = (od_in * 25.4) / cos(30), $fn = 6);
            circle(d = bore_d, $fn = 20);
        }
}

// Rivnuts, Heat-Set Inserts, Tube Nuts, Quick-Release Pins & Wire Grommets
module frc_rivnut(thread = "1/4-20") {
    dims = thread == "#10-32" ? [9.8, 1.0, 7.1, 11.5, 4.1] : [12.7, 1.3, 9.8, 14.5, 5.2];
    part(str(thread, " Rivnut"), material = "steel", process = "cots", mass_g = 3.5,
         color = [0.76, 0.78, 0.80, 1], exclude_from_collision = true)
    color([0.76, 0.78, 0.80, 1])
    linear_extrude(height = dims[3], convexity = 4)
        difference() {
            circle(d = dims[2], $fn = 24);
            circle(d = dims[4], $fn = 20);
        }
}
module frc_heat_set_insert(thread = "#10-32") {
    dims = thread == "M3" ? [4.6, 5.7, 2.5] :
           thread == "M4" ? [6.0, 8.1, 3.3] :
           thread == "1/4-20" ? [9.5, 12.7, 5.1] : [7.1, 9.5, 4.1];
    part(str(thread, " Heat-Set Insert"), material = "brass", process = "cots", mass_g = 2.0,
         color = [0.85, 0.68, 0.25, 1], exclude_from_collision = true)
    color([0.85, 0.68, 0.25, 1])
    linear_extrude(height = dims[1], convexity = 4)
        difference() {
            circle(d = dims[0], $fn = 20);
            circle(d = dims[2], $fn = 18);
        }
}
module frc_tube_nut_1_1() {
    part("1x1 Tube Star Nut", material = "steel", process = "cots", mass_g = 12,
         color = [0.65, 0.67, 0.70, 1], exclude_from_collision = true)
    color([0.65, 0.67, 0.70, 1])
    linear_extrude(height = 12.7, convexity = 4)
        difference() {
            square([19.05, 19.05], center = true);
            circle(d = 5.1, $fn = 20);
        }
}
module frc_quick_release_pin(dia_in = 0.25, grip_in = 2.0) {
    d = dia_in * 25.4;
    part(str(dia_in, "in Quick-Release Pin x ", grip_in, "in"), material = "stainless",
         process = "cots", mass_g = 22, color = [0.78, 0.80, 0.83, 1], exclude_from_collision = true)
    color([0.78, 0.80, 0.83, 1]) {
        cylinder(h = grip_in * 25.4 + 6.0, d = d, $fn = 20);
        translate([0, 0, -14.0])
            cylinder(h = 14.1, d = d * 2.0, $fn = 24);
    }
}
module frc_wire_grommet(panel_hole_in = 0.625, panel_t_in = 0.125) {
    hd = panel_hole_in * 25.4;
    pt = panel_t_in * 25.4;
    part(str(panel_hole_in, "in Wire Grommet"), material = "rubber", process = "cots", mass_g = 3,
         color = [0.14, 0.14, 0.16, 1], exclude_from_collision = true)
    color([0.14, 0.14, 0.16, 1])
    translate([0, 0, -2.0])
    linear_extrude(height = pt + 4.0, convexity = 6)
        difference() {
            circle(d = hd + 5.0, $fn = 32);
            circle(d = max(4.0, hd - 3.2), $fn = 28);
        }
}
