// FRC Bearings, Shafts, Spacers, Wheels, Pulleys & Gears
use <units.scad>
use <patterns.scad>

// Flanged 1/2" or 3/8" Hex Bearing (flange seat at Z = 0, flange along -Z, barrel along +Z)
module frc_flanged_hex_bearing(bore_in = 0.5, od_in = 1.125, width = 7.9375,
                               flange_od_in = 1.225, flange_t = 1.5875,
                               name = "", pn = "", vendor = "WCP", mass_g = 22) {
    od = od_in * 25.4;
    f_od = flange_od_in * 25.4;
    af = bore_in * 25.4;
    part_nm = name != "" ? name : str(od_in, "in Flanged ", bore_in, "in Hex Bearing");
    part(part_nm, material = "stainless", process = "cots", mass_g = mass_g, part_number = pn,
         vendor = vendor, color = [0.76, 0.78, 0.80, 1]) {
        color([0.76, 0.78, 0.80, 1])
        translate([0, 0, -flange_t])
        linear_extrude(height = width, convexity = 6)
            difference() {
                circle(d = od, $fn = 48);
                circle(d = af / cos(30), $fn = 6);
            }
        color([0.72, 0.74, 0.76, 1])
        translate([0, 0, -flange_t])
        linear_extrude(height = flange_t, convexity = 6)
            difference() {
                circle(d = f_od, $fn = 48);
                circle(d = od - 0.5, $fn = 48);
            }
    }
}

// Solid or hollow ThunderHex shaft extruded 0..length along +Z
module frc_hex_shaft(length = 254, nominal_in = 0.5, hollow = true, bore_d = 5.105,
                     material = "6061-Al", color = [0.78, 0.80, 0.83, 1]) {
    af = nominal_in * 25.4;
    part(str(nominal_in, "in Hex Shaft ", round(length), "mm"), material = material, process = "cots",
         color = color)
    color(color)
    linear_extrude(height = length, convexity = 4)
        difference() {
            circle(d = af / cos(30), $fn = 6);
            if (hollow && bore_d > 0.5 && bore_d < af - 2.0) {
                circle(d = bore_d, $fn = 24);
            }
        }
}

// Configurable Aluminum Hex Spacer (for 0.5" or 0.375" hex shaft)
module frc_hex_spacer(length_in = 1.0, od_in = 0.75, bore_in = 0.5,
                      color = [0.80, 0.82, 0.85, 1], name = "") {
    len_mm = length_in * 25.4;
    od = od_in * 25.4;
    af = bore_in * 25.4;
    part_nm = name != "" ? name : str("Hex Spacer ", length_in, "in");
    part(part_nm, material = "6061-Al", process = "cots", thickness = len_mm, color = color)
    color(color)
    linear_extrude(height = len_mm, convexity = 4)
        difference() {
            circle(d = od, $fn = 36);
            circle(d = af / cos(30), $fn = 6);
        }
}

// FRC Wheel (Stealth, Compliant, or Colson) with core + tire
module frc_wheel(od_in = 4.0, width_in = 1.0, bore_in = 0.5, tire_color = [0.16, 0.16, 0.18, 1],
                 hub_color = [0.75, 0.77, 0.80, 1], mass_g = 210, name = "") {
    od = od_in * 25.4;
    w = width_in * 25.4;
    rim_od = max(od * 0.65, od - 16.0);
    af = bore_in * 25.4;
    part_nm = name != "" ? name : str(od_in, "in x ", width_in, "in Wheel");
    part(part_nm, material = "rubber", process = "cots", mass_g = mass_g, color = tire_color) {
        color(tire_color)
        linear_extrude(height = w, convexity = 6)
            difference() {
                circle(d = od, $fn = 64);
                circle(d = rim_od - 0.5, $fn = 48);
            }
        color(hub_color)
        linear_extrude(height = w, convexity = 6)
            difference() {
                circle(d = rim_od, $fn = 48);
                circle(d = af / cos(30), $fn = 6);
            }
    }
}

// Configurable HTD-5M Timing Pulley (pitch = 5 mm)
module frc_htd5m_pulley(teeth = 24, width_mm = 15.0, bore_in = 0.5, flanged = true,
                        color = [0.20, 0.20, 0.22, 1], name = "") {
    pd = teeth * 5.0 / 3.14159265358979;
    flange_d = pd + 5.0;
    af = bore_in * 25.4;
    part_nm = name != "" ? name : str(teeth, "T HTD-5M Pulley");
    part(part_nm, material = "6061-Al", process = "cots", color = color)
    color(color) {
        linear_extrude(height = width_mm, convexity = 6)
            difference() {
                circle(d = pd, $fn = max(24, teeth * 2));
                circle(d = af / cos(30), $fn = 6);
            }
        if (flanged) {
            for (z_fl = [0, width_mm - 1.5]) {
                translate([0, 0, z_fl])
                linear_extrude(height = 1.5, convexity = 6)
                    difference() {
                        circle(d = flange_d, $fn = max(24, teeth * 2));
                        circle(d = pd - 0.8, $fn = max(24, teeth * 2));
                    }
            }
        }
    }
}

// Configurable 20DP Spur Gear (pitch = 25.4/20 = 1.27 mm, addendum = 1.27 mm)
module frc_spur_gear(teeth = 36, dp = 20, face_width_in = 0.375, bore_type = "hex", bore_in = 0.5,
                     bore_mm = 8.0, pocketed = false, color = [0.76, 0.78, 0.80, 1], name = "") {
    pd = (teeth / dp) * 25.4;
    od = ((teeth + 2.0) / dp) * 25.4;
    rd = ((teeth - 2.5) / dp) * 25.4;
    fw = face_width_in * 25.4;
    af = bore_in * 25.4;
    tooth_w = 0.5 * (pd * 3.14159265 / teeth);
    part_nm = name != "" ? name : str(teeth, "T ", dp, "DP Gear");
    part(part_nm, material = "steel", process = "cots", color = color)
    color(color)
    linear_extrude(height = fw, convexity = 10)
        difference() {
            union() {
                circle(d = rd, $fn = max(24, teeth));
                for (i = [0 : teeth - 1]) {
                    rotate(i * 360 / teeth)
                        translate([rd / 2 - 0.4, -tooth_w * 0.42])
                            square([(od - rd) / 2 + 0.4, tooth_w * 0.84]);
                }
            }
            if (bore_type == "round") {
                circle(d = bore_mm, $fn = 32);
            } else if (bore_type == "maxspline") {
                frc_maxspline_bore_2d();
            } else {
                circle(d = af / cos(30), $fn = 6);
            }
            if (pocketed && rd > 48.0) {
                bore_r = (bore_type == "maxspline") ? 18.0 : (bore_type == "round" ? bore_mm / 2 : af / (2 * cos(30)));
                inner_r = bore_r + 6.0;
                outer_r = rd / 2 - 6.0;
                pock_d = min(18.0, outer_r - inner_r);
                if (pock_d >= 6.0) {
                    pock_r = (inner_r + outer_r) / 2;
                    for (k = [0 : 5]) {
                        rotate(k * 60 + 30)
                            translate([pock_r, 0])
                                circle(d = pock_d, $fn = 24);
                    }
                }
            }
        }
}

module frc_spur_gear_20dp(teeth = 36, face_width_in = 0.375, bore_in = 0.5,
                          bore_type = "hex", bore_mm = 8.0, pocketed = false,
                          color = [0.76, 0.78, 0.80, 1], name = "") {
    frc_spur_gear(teeth = teeth, dp = 20, face_width_in = face_width_in, bore_type = bore_type,
                  bore_in = bore_in, bore_mm = bore_mm, pocketed = pocketed,
                  color = color, name = name);
}

module frc_spur_gear_32dp(teeth = 48, face_width_in = 0.25, bore_type = "hex", bore_in = 0.5,
                          bore_mm = 5.0, pocketed = false,
                          color = [0.76, 0.78, 0.80, 1], name = "") {
    frc_spur_gear(teeth = teeth, dp = 32, face_width_in = face_width_in, bore_type = bore_type,
                  bore_in = bore_in, bore_mm = bore_mm, pocketed = pocketed,
                  color = color, name = name);
}

module frc_spur_gear_10dp(teeth = 24, face_width_in = 0.5, bore_type = "hex", bore_in = 0.5,
                          bore_mm = 8.0, pocketed = false,
                          color = [0.68, 0.70, 0.73, 1], name = "") {
    frc_spur_gear(teeth = teeth, dp = 10, face_width_in = face_width_in, bore_type = bore_type,
                  bore_in = bore_in, bore_mm = bore_mm, pocketed = pocketed,
                  color = color, name = name);
}

// 45-degree Straight Bevel Gear envelope (back face at Z = 0, cone tapering toward +Z)
module frc_bevel_gear(teeth = 36, dp = 20, face_width_in = 0.375, bore_in = 0.5,
                      color = [0.72, 0.74, 0.77, 1], name = "") {
    pd = (teeth / dp) * 25.4;
    fw = face_width_in * 25.4;
    h = fw * 0.7071;
    top_d = max(bore_in * 25.4 + 4.0, pd - 2.0 * h);
    af = bore_in * 25.4;
    part_nm = name != "" ? name : str(teeth, "T ", dp, "DP Bevel Gear");
    part(part_nm, material = "steel", process = "cots", color = color)
    color(color)
    difference() {
        cylinder(h = h, d1 = pd + 1.2, d2 = top_d, $fn = max(36, teeth * 2));
        translate([0, 0, -0.5])
            linear_extrude(height = h + 1.0, convexity = 4)
                circle(d = af / cos(30), $fn = 6);
    }
}

// ============================================================================
// Additional Bearings (Radial, Flanged Inch, X-Contact Turret, Lazy Susan, Cam Follower)
// ============================================================================
module frc_radial_bearing(id_mm = 12.7, od_mm = 28.575, width_mm = 7.9375, flanged = false,
                          flange_od_mm = 31.115, flange_t_mm = 1.5875,
                          name = "", pn = "", vendor = "WCP/AndyMark", mass_g = 20) {
    part_nm = name != "" ? name : str(round(id_mm * 10) / 10, "x", round(od_mm * 10) / 10, " Bearing");
    z_off = flanged ? -flange_t_mm : 0;
    part(part_nm, material = "stainless", process = "cots", mass_g = mass_g,
         part_number = pn, vendor = vendor, color = [0.76, 0.78, 0.80, 1]) {
        color([0.76, 0.78, 0.80, 1])
        translate([0, 0, z_off])
        linear_extrude(height = width_mm, convexity = 6)
            difference() {
                circle(d = od_mm, $fn = 48);
                circle(d = id_mm, $fn = 36);
            }
        if (flanged) {
            color([0.72, 0.74, 0.76, 1])
            translate([0, 0, z_off])
            linear_extrude(height = flange_t_mm, convexity = 6)
                difference() {
                    circle(d = flange_od_mm, $fn = 48);
                    circle(d = od_mm - 0.5, $fn = 48);
                }
        }
    }
}

module frc_bearing_r188_flanged() {
    frc_radial_bearing(6.35, 12.7, 4.7625, true, 13.89, 1.14,
                       "FR188ZZ Flanged Bearing", "FR188ZZ", "AndyMark", 4);
}
module frc_bearing_r6_flanged() {
    frc_radial_bearing(9.525, 22.225, 7.14, true, 24.61, 1.57,
                       "FR6ZZ Flanged Bearing", "am-0028", "AndyMark", 12);
}
module frc_bearing_r8_flanged() {
    frc_radial_bearing(12.7, 28.575, 7.9375, true, 31.115, 1.5875,
                       "FR8ZZ Flanged Bearing", "am-0030", "AndyMark", 24);
}
module frc_xcontact_bearing(id_in = 3.5, od_in = 4.0, width_in = 0.25) {
    frc_radial_bearing(id_in * 25.4, od_in * 25.4, width_in * 25.4, false, 0, 0,
                       str("X-Contact Bearing ", od_in, "in OD"), "TTB-0003", "ThriftyBot", 85);
}
module frc_lazy_susan_bearing(od_in = 10.0, id_in = 7.25, height_mm = 8.5) {
    frc_radial_bearing(id_in * 25.4, od_in * 25.4, height_mm, false, 0, 0,
                       str("Lazy Susan Bearing ", od_in, "in"), "LS-10", "Generic", 420);
}
module frc_cam_follower_kr16() {
    part("CF6/KR16 Cam Follower", material = "steel", process = "cots", mass_g = 19,
         part_number = "CF6-KR16", vendor = "Generic", color = [0.74, 0.76, 0.79, 1]) {
        color([0.74, 0.76, 0.79, 1])
            cylinder(h = 11.0, d = 16.0, $fn = 36);
        color([0.52, 0.54, 0.58, 1])
            translate([0, 0, -16.0])
                cylinder(h = 16.1, d = 6.0, $fn = 24);
    }
}

// ============================================================================
// Hex Shaft Collars & REV ION MAXSpline Components
// ============================================================================
module frc_hex_shaft_collar(bore_in = 0.5, od_in = 0, width_in = 0.375,
                            color = [0.22, 0.23, 0.26, 1], name = "") {
    af = bore_in * 25.4 + 0.12;
    od = od_in > 0 ? od_in * 25.4 : (bore_in * 25.4 + 19.05);
    w = width_in * 25.4;
    part_nm = name != "" ? name : str(bore_in, "in Hex Shaft Collar");
    part(part_nm, material = "6061-Al", process = "cots", mass_g = 18,
         part_number = "am-1526", vendor = "AndyMark/WCP", color = color)
    color(color)
    linear_extrude(height = w, convexity = 6)
        difference() {
            circle(d = od, $fn = 36);
            circle(d = af / cos(30), $fn = 6);
        }
}

// REV ION MAXSpline hollow shaft (REV-21-2520: 28.4 mm body, 6 lobes to 32.3 mm, 25.4 mm ID)
module frc_maxspline_shaft(length = 254, color = [0.78, 0.80, 0.83, 1]) {
    part(str("MAXSpline Shaft ", round(length), "mm"), material = "6061-Al", process = "cots",
         part_number = "REV-21-2520", vendor = "REV Robotics", color = color)
    color(color)
    linear_extrude(height = length, convexity = 8)
        difference() {
            union() {
                circle(d = 28.4, $fn = 48);
                for (i = [0 : 5]) {
                    rotate(i * 60)
                        translate([0, -3.5])
                            square([16.15, 7.0]);
                }
            }
            circle(d = 25.4, $fn = 40);
        }
}

// REV MAXSpline Clamping Shaft Collar (REV-21-2581: 66.7 mm OD x 12.7 mm wide, 62 g)
module frc_maxspline_collar(color = [0.18, 0.19, 0.22, 1]) {
    part("REV MAXSpline Collar", material = "6061-Al", process = "cots", mass_g = 62,
         part_number = "REV-21-2581", vendor = "REV Robotics", color = color)
    color(color)
    linear_extrude(height = 12.7, convexity = 8)
        difference() {
            circle(d = 66.7, $fn = 48);
            frc_maxspline_bore_2d(0.15);
        }
}

// ============================================================================
// GT2-3mm Timing Pulley & Closed-Loop Timing Belt Helpers
// ============================================================================
module frc_gt2_3m_pulley(teeth = 24, width_mm = 9.0, bore_in = 0.5, flanged = true,
                         color = [0.22, 0.24, 0.26, 1], name = "") {
    pd = teeth * 3.0 / 3.14159265358979;
    flange_d = pd + 4.0;
    af = bore_in * 25.4;
    part_nm = name != "" ? name : str(teeth, "T GT2-3M Pulley");
    part(part_nm, material = "6061-Al", process = "cots", vendor = "VEXpro/WCP", color = color)
    color(color) {
        linear_extrude(height = width_mm, convexity = 6)
            difference() {
                circle(d = pd, $fn = max(24, teeth * 2));
                circle(d = af / cos(30), $fn = 6);
            }
        if (flanged) {
            for (z_fl = [0, width_mm - 1.2]) {
                translate([0, 0, z_fl])
                linear_extrude(height = 1.2, convexity = 6)
                    difference() {
                        circle(d = flange_d, $fn = max(24, teeth * 2));
                        circle(d = pd - 0.8, $fn = max(24, teeth * 2));
                    }
            }
        }
    }
}

// Exact center-to-center distance (mm) for an integer-tooth closed-loop timing belt
function frc_belt_center_dist(t1, t2, belt_teeth, pitch_mm = 5.0) =
    let(
        ta = min(t1, t2),
        tb = max(t1, t2),
        ra = ta * pitch_mm / (2 * 3.14159265358979),
        rb = tb * pitch_mm / (2 * 3.14159265358979)
    )
    _frc_chain_solve_c(belt_teeth, ta, tb, ra, rb, pitch_mm, abs(rb - ra) + 1.0,
                       belt_teeth * pitch_mm * 0.5);

// Closed-loop timing belt envelope (inner face clears pulley pitch radius by +0.25 mm)
module frc_timing_belt(p1 = [0, 0], t1 = 18, p2 = [120, 0], t2 = 24, pitch_mm = 5.0,
                       width_mm = 15.0, z = 0, thickness_mm = 2.2,
                       color = [0.12, 0.12, 0.14, 1], name = "") {
    r1 = t1 * pitch_mm / (2 * 3.14159265358979) + 0.25;
    r2 = t2 * pitch_mm / (2 * 3.14159265358979) + 0.25;
    belt_w = max(2.0, width_mm - 3.6); // fits cleanly between 1.5 mm end flanges
    z_lo = z + (width_mm - belt_w) / 2;
    part_nm = name != "" ? name : str("Timing Belt ", pitch_mm, "mm (", round(width_mm), "mm W)");
    part(part_nm, material = "rubber", process = "cots", color = color)
    color(color)
    translate([0, 0, z_lo])
    linear_extrude(height = belt_w, convexity = 6)
        difference() {
            hull() {
                translate(p1) circle(r = r1 + thickness_mm, $fn = 48);
                translate(p2) circle(r = r2 + thickness_mm, $fn = 48);
            }
            hull() {
                translate(p1) circle(r = r1, $fn = 48);
                translate(p2) circle(r = r2, $fn = 48);
            }
        }
}

// ============================================================================
// Compliant Wheels, Rollers, Constant-Force Spring & Igus Cable Carrier
// ============================================================================
function _frc_durometer_color(duro) =
    duro <= 30 ? [0.12, 0.62, 0.30, 1] :
    duro <= 35 ? [0.18, 0.68, 0.32, 1] :
    duro <= 40 ? [0.12, 0.38, 0.80, 1] :
    duro <= 50 ? [0.46, 0.48, 0.52, 1] :
    duro <= 60 ? [0.22, 0.24, 0.27, 1] :
                 [0.12, 0.12, 0.14, 1];

// Compliant Wheel (am-3480 / am-3945) with flexible spokes & durometer color
module frc_compliant_wheel(od_in = 4.0, width_in = 1.0, bore_type = "hex", bore_in = 0.5,
                           durometer = 35, name = "") {
    od = od_in * 25.4;
    w = width_in * 25.4;
    col = _frc_durometer_color(durometer);
    hub_d = (bore_type == "maxspline") ? 44.0 : max(24.0, bore_in * 25.4 + 14.0);
    part_nm = name != "" ? name : str(od_in, "in ", durometer, "A Compliant Wheel");
    part(part_nm, material = "rubber", process = "cots", mass_g = round(od_in * width_in * 38),
         vendor = "AndyMark/REV", color = col)
    color(col)
    linear_extrude(height = w, convexity = 10)
        difference() {
            union() {
                difference() {
                    circle(d = od, $fn = 64);
                    circle(d = od - 12.0, $fn = 48);
                }
                circle(d = hub_d, $fn = 36);
                for (i = [0 : 11]) {
                    rotate(i * 30)
                        translate([hub_d / 2 - 2.0, -2.2])
                            square([(od - hub_d) / 2, 4.4]);
                }
            }
            if (bore_type == "maxspline") {
                frc_maxspline_bore_2d(0.15);
            } else {
                circle(d = (bore_in * 25.4 + 0.15) / cos(30), $fn = 6);
            }
        }
}

// AndyMark Sushi Roller (am-4541: 1.625" OD x 2.0" wide hex-bore intake roller)
module frc_sushi_roller(od_in = 1.625, length_in = 2.0, bore_in = 0.5,
                        color = [0.85, 0.28, 0.12, 1]) {
    od = od_in * 25.4;
    len_mm = length_in * 25.4;
    af = bore_in * 25.4 + 0.15;
    part(str("Sushi Roller ", od_in, "x", length_in, "in"), material = "rubber", process = "cots",
         mass_g = 45, part_number = "am-4541", vendor = "AndyMark", color = color)
    color(color)
    linear_extrude(height = len_mm, convexity = 6)
        difference() {
            circle(d = od, $fn = 36);
            circle(d = af / cos(30), $fn = 6);
        }
}

// WCP Stub Roller / Dead-Axle Intake Roller Tube (WCP-1742)
module frc_stub_roller(od_in = 1.25, length_in = 12.0, shaft_od_in = 0.5,
                       color = [0.76, 0.78, 0.80, 1]) {
    od = od_in * 25.4;
    len_mm = length_in * 25.4;
    id = shaft_od_in * 25.4 + 0.5;
    part(str("Stub Roller ", od_in, "x", length_in, "in"), material = "6061-Al", process = "cots",
         part_number = "WCP-1742", vendor = "WCP", color = color)
    color(color)
    linear_extrude(height = len_mm, convexity = 6)
        difference() {
            circle(d = od, $fn = 36);
            circle(d = id, $fn = 24);
        }
}

// Constant-Force Spring Coil (McMaster 9293K118 envelope, 48 g)
module frc_constant_force_spring(od_mm = 30.0, width_mm = 19.05, wall_mm = 4.0) {
    part("Constant-Force Spring", material = "stainless", process = "cots", mass_g = 48,
         part_number = "9293K118", vendor = "McMaster", color = [0.68, 0.70, 0.74, 1])
    color([0.68, 0.70, 0.74, 1])
    linear_extrude(height = width_mm, convexity = 6)
        difference() {
            circle(d = od_mm, $fn = 40);
            circle(d = max(4.0, od_mm - 2 * wall_mm), $fn = 32);
        }
}

// Igus Cable Carrier / Energy Chain U-loop envelope (centered in Y, bottom leg seated at Z = 0)
module frc_cable_carrier(straight_mm = 200, bend_r_mm = 38.0, width_mm = 22.0, height_mm = 15.0) {
    part(str("Cable Carrier ", round(straight_mm), "mm"), material = "nylon", process = "cots",
         mass_g = round((straight_mm * 2 + bend_r_mm * 3.14) * 0.14), vendor = "Igus",
         color = [0.14, 0.14, 0.16, 1])
    color([0.14, 0.14, 0.16, 1])
    translate([0, width_mm / 2, bend_r_mm + height_mm / 2])
    rotate([90, 0, 0])
    linear_extrude(height = width_mm, convexity = 6)
        union() {
            // Lower straight run
            translate([0, -bend_r_mm - height_mm / 2])
                square([straight_mm, height_mm]);
            // Upper straight run
            translate([0, bend_r_mm - height_mm / 2])
                square([straight_mm, height_mm]);
            // 180-degree return bend
            translate([straight_mm, 0])
            difference() {
                circle(r = bend_r_mm + height_mm / 2, $fn = 36);
                circle(r = max(2.0, bend_r_mm - height_mm / 2), $fn = 36);
                translate([-bend_r_mm - height_mm, -bend_r_mm - height_mm])
                    square([bend_r_mm + height_mm, 2 * (bend_r_mm + height_mm)]);
            }
        }
}

// ============================================================================
// ANSI #25 Roller Chain (1/4" = 6.35 mm pitch) & Parametric Sprockets
// ============================================================================
function _frc_clamp(x, lo, hi) = min(hi, max(lo, x));

// Exact ANSI roller chain pitch radius
function frc_sprocket_pitch_r(teeth, pitch = 6.35) =
    pitch / (2 * sin(180 / teeth));

function _frc_chain_links_at_c(c, t1, t2, r1, r2, pitch) =
    let(
        dr = r2 - r1,
        a_deg = asin(_frc_clamp(dr / c, -0.999999, 0.999999)),
        span = sqrt(max(0.0, c * c - dr * dr))
    )
    (2 * span) / pitch + ((180 - 2 * a_deg) / 360) * t1 + ((180 + 2 * a_deg) / 360) * t2;

function _frc_chain_solve_c(target_links, t1, t2, r1, r2, pitch, lo, hi, it = 0) =
    it >= 36 ? 0.5 * (lo + hi) :
    let(mid = 0.5 * (lo + hi))
    (_frc_chain_links_at_c(mid, t1, t2, r1, r2, pitch) < target_links)
        ? _frc_chain_solve_c(target_links, t1, t2, r1, r2, pitch, mid, hi, it + 1)
        : _frc_chain_solve_c(target_links, t1, t2, r1, r2, pitch, lo, mid, it + 1);

// Exact center-to-center distance (mm) for an integer link count (default ANSI #25 pitch = 6.35 mm)
function frc_chain_center_dist(t1, t2, links, pitch = 6.35) =
    let(
        ta = min(t1, t2),
        tb = max(t1, t2),
        ra = frc_sprocket_pitch_r(ta, pitch),
        rb = frc_sprocket_pitch_r(tb, pitch)
    )
    _frc_chain_solve_c(links, ta, tb, ra, rb, pitch, abs(rb - ra) + 1.0, links * pitch * 0.5);

// Sprocket 1 & 2 phase angles (deg) so tooth valleys align with tangent chain rollers
function frc_chain_sprocket1_angle(p1, t1, p2, t2, pitch = 6.35) =
    let(
        r1 = frc_sprocket_pitch_r(t1, pitch),
        r2 = frc_sprocket_pitch_r(t2, pitch),
        dx = p2[0] - p1[0],
        dy = p2[1] - p1[1],
        c = sqrt(dx * dx + dy * dy),
        base_deg = atan2(dy, dx),
        a_deg = asin(_frc_clamp((r2 - r1) / c, -0.999999, 0.999999))
    )
    base_deg + 90 + a_deg;

function frc_chain_sprocket2_angle(p1, t1, p2, t2, pitch = 6.35) =
    let(
        r1 = frc_sprocket_pitch_r(t1, pitch),
        r2 = frc_sprocket_pitch_r(t2, pitch),
        dx = p2[0] - p1[0],
        dy = p2[1] - p1[1],
        c = sqrt(dx * dx + dy * dy),
        base_deg = atan2(dy, dx),
        a_deg = asin(_frc_clamp((r2 - r1) / c, -0.999999, 0.999999)),
        span_links = sqrt(max(0.01, c * c - (r2 - r1) * (r2 - r1))) / pitch,
        rem = span_links - floor(span_links),
        rem_to_next = (rem < 1e-5) ? 0 : (1.0 - rem)
    )
    base_deg + 90 + a_deg - rem_to_next * (360 / t2);

// ANSI #25 Chain Sprocket (outer teeth & pockets rotate by phase_deg; hex bore stays at 0 deg)
// bore_type: "hex" (1/2" or 3/8" hex) | "spline_xs" (8mm Kraken SplineXS) | "round"
module frc_sprocket_25(teeth = 15, bore_type = "hex", bore_in = 0.5, bore_mm = 8.15,
                       thickness = 2.8, hub_h = 0, hub_od = 0, phase_deg = 0,
                       lightening_holes = true, color = [0.20, 0.22, 0.25, 1], name = "") {
    pitch = 6.35;
    rp = frc_sprocket_pitch_r(teeth, pitch);
    ro = rp + 1.35;
    valley_d = 3.70; // > 3.302 mm #25 roller OD for clean mesh clearance
    af = bore_in * 25.4 + 0.12;
    eff_hub_od = hub_od > 0 ? hub_od : min(rp * 2 - 7.0, (bore_type == "hex" ? af / cos(30) + 8.0 : bore_mm + 8.0));
    part_nm = name != "" ? name : str(teeth, "T #25 Sprocket");

    part(part_nm, material = "7075-Al", process = "cots", vendor = "WCP/REV", color = color)
    color(color) {
        linear_extrude(height = thickness, convexity = 10)
            difference() {
                rotate(phase_deg)
                difference() {
                    circle(r = ro, $fn = max(48, teeth * 4));
                    for (i = [0 : teeth - 1]) {
                        ang = i * 360 / teeth;
                        hull() {
                            translate([rp * cos(ang), rp * sin(ang)])
                                circle(d = valley_d, $fn = 20);
                            translate([(ro + 1.2) * cos(ang), (ro + 1.2) * sin(ang)])
                                circle(d = valley_d + 1.4, $fn = 20);
                        }
                    }
                    if (lightening_holes && rp > 26) {
                        pock_r = (rp - 4.5 + eff_hub_od / 2 + 2.0) / 2;
                        pock_d = min(14.0, (rp - 4.5) - (eff_hub_od / 2 + 2.0));
                        if (pock_d >= 5.0) {
                            for (k = [0 : 5]) {
                                ang = k * 60 + 15;
                                translate([pock_r * cos(ang), pock_r * sin(ang)])
                                    circle(d = pock_d, $fn = 28);
                            }
                        }
                    }
                }
                if (bore_type == "hex") {
                    circle(d = af / cos(30), $fn = 6);
                } else {
                    circle(d = bore_mm, $fn = 32);
                }
            }
        if (hub_h > 0 && eff_hub_od > 0) {
            translate([0, 0, -hub_h])
            linear_extrude(height = hub_h + 0.05, convexity = 6)
                difference() {
                    circle(d = eff_hub_od, $fn = 36);
                    if (bore_type == "hex") {
                        circle(d = af / cos(30), $fn = 6);
                    } else {
                        circle(d = bore_mm, $fn = 32);
                    }
                }
        }
    }
}

function _frc_chain_link_pos(u, p1, t1, r1, p2, t2, r2, pitch, base_deg, a_deg, span_l, arc2_l) =
    let(
        ang_top = base_deg + 90 + a_deg,
        ang_bot = base_deg - 90 - a_deg,
        u_top = [cos(base_deg + a_deg), sin(base_deg + a_deg)],
        u_bot = [-cos(base_deg - a_deg), -sin(base_deg - a_deg)],
        t1_top = p1 + r1 * [cos(ang_top), sin(ang_top)],
        t2_bot = p2 + r2 * [cos(ang_bot), sin(ang_bot)]
    )
    (u < span_l) ? (t1_top + (u * pitch) * u_top) :
    (u < span_l + arc2_l) ? (
        let(phi = ang_top - (u - span_l) * (360 / t2))
        p2 + r2 * [cos(phi), sin(phi)]
    ) :
    (u < 2 * span_l + arc2_l) ? (
        t2_bot + ((u - span_l - arc2_l) * pitch) * u_bot
    ) : (
        let(phi = ang_bot - (u - 2 * span_l - arc2_l) * (360 / t1))
        p1 + r1 * [cos(phi), sin(phi)]
    );

// Parametric ANSI #25 Roller Chain loop wrapped around two sprockets (mid-plane at z + sprocket_t/2)
module frc_roller_chain_25(p1 = [0, 0], t1 = 15, p2 = [120, 0], t2 = 38, z = 0, sprocket_t = 2.8,
                           roller_color = [0.42, 0.44, 0.48, 1],
                           plate_color = [0.24, 0.25, 0.28, 1], name = "") {
    pitch = 6.35;
    r1 = frc_sprocket_pitch_r(t1, pitch);
    r2 = frc_sprocket_pitch_r(t2, pitch);
    dx = p2[0] - p1[0];
    dy = p2[1] - p1[1];
    c = sqrt(dx * dx + dy * dy);
    base_deg = atan2(dy, dx);
    a_deg = asin(_frc_clamp((r2 - r1) / c, -0.999999, 0.999999));
    span_l = sqrt(max(0.01, c * c - (r2 - r1) * (r2 - r1))) / pitch;
    arc2_l = ((180 + 2 * a_deg) / 360) * t2;
    arc1_l = ((180 - 2 * a_deg) / 360) * t1;
    total_l = 2 * span_l + arc2_l + arc1_l;
    n_links = max(6, round(total_l));
    step_l = total_l / n_links;
    z_mid = z + sprocket_t / 2;
    part_nm = name != "" ? name : str("#25 Roller Chain (", n_links, "L)");

    pts = [for (i = [0 : n_links - 1])
        _frc_chain_link_pos(i * step_l, p1, t1, r1, p2, t2, r2, pitch, base_deg, a_deg, span_l, arc2_l)];

    part(part_nm, material = "steel", process = "cots", mass_g = round(n_links * 2.35),
         vendor = "WCP/REV", color = plate_color) {
        color(roller_color)
        translate([0, 0, z_mid - 1.50])
        linear_extrude(height = 3.00, convexity = 6)
            for (i = [0 : n_links - 1]) {
                translate(pts[i]) circle(d = 3.20, $fn = 16);
            }
        color(plate_color)
        for (i = [0 : n_links - 1]) {
            pa = pts[i];
            pb = pts[(i + 1) % n_links];
            is_outer = (i % 2 == 0);
            z_off = is_outer ? 2.25 : 1.62;
            plate_t = 0.58;
            plate_w = is_outer ? 4.8 : 5.2;
            for (sz = [-1, 1]) {
                z_lo = (sz > 0) ? (z_mid + z_off) : (z_mid - z_off - plate_t);
                translate([0, 0, z_lo])
                linear_extrude(height = plate_t, convexity = 4)
                    hull() {
                        translate(pa) circle(d = plate_w, $fn = 14);
                        translate(pb) circle(d = plate_w, $fn = 14);
                    }
            }
        }
    }
}

// ============================================================================
// ANSI #35 Roller Chain (3/8" = 9.525 mm pitch), Sprockets & Tensioner Block
// ============================================================================
module frc_sprocket_35(teeth = 15, bore_type = "hex", bore_in = 0.5, bore_mm = 28.575,
                       thickness = 4.2, hub_h = 0, hub_od = 0, phase_deg = 0,
                       lightening_holes = true, color = [0.22, 0.24, 0.28, 1], name = "") {
    pitch = 9.525;
    rp = frc_sprocket_pitch_r(teeth, pitch);
    ro = rp + 2.15;
    valley_d = 5.60; // > 5.08 mm #35 roller OD for clean mesh clearance
    af = bore_in * 25.4 + 0.12;
    eff_hub_od = hub_od > 0 ? hub_od : min(rp * 2 - 10.0,
        (bore_type == "hex" ? af / cos(30) + 10.0 : bore_mm + 10.0));
    part_nm = name != "" ? name : str(teeth, "T #35 Sprocket");

    part(part_nm, material = "7075-Al", process = "cots", vendor = "WCP/VEXpro", color = color)
    color(color) {
        linear_extrude(height = thickness, convexity = 10)
            difference() {
                rotate(phase_deg)
                difference() {
                    circle(r = ro, $fn = max(48, teeth * 4));
                    for (i = [0 : teeth - 1]) {
                        ang = i * 360 / teeth;
                        hull() {
                            translate([rp * cos(ang), rp * sin(ang)])
                                circle(d = valley_d, $fn = 20);
                            translate([(ro + 1.8) * cos(ang), (ro + 1.8) * sin(ang)])
                                circle(d = valley_d + 2.0, $fn = 20);
                        }
                    }
                    if (lightening_holes && rp > 34) {
                        pock_r = (rp - 6.5 + eff_hub_od / 2 + 3.0) / 2;
                        pock_d = min(18.0, (rp - 6.5) - (eff_hub_od / 2 + 3.0));
                        if (pock_d >= 6.0) {
                            for (k = [0 : 5]) {
                                ang = k * 60 + 15;
                                translate([pock_r * cos(ang), pock_r * sin(ang)])
                                    circle(d = pock_d, $fn = 28);
                            }
                        }
                    }
                }
                if (bore_type == "hex") {
                    circle(d = af / cos(30), $fn = 6);
                } else if (bore_type == "maxspline") {
                    frc_maxspline_bore_2d(0.15);
                } else {
                    circle(d = bore_mm, $fn = 36);
                }
            }
        if (hub_h > 0 && eff_hub_od > 0) {
            translate([0, 0, -hub_h])
            linear_extrude(height = hub_h + 0.05, convexity = 6)
                difference() {
                    circle(d = eff_hub_od, $fn = 36);
                    if (bore_type == "hex") {
                        circle(d = af / cos(30), $fn = 6);
                    } else if (bore_type == "maxspline") {
                        frc_maxspline_bore_2d(0.15);
                    } else {
                        circle(d = bore_mm, $fn = 36);
                    }
                }
        }
    }
}

module frc_roller_chain_35(p1 = [0, 0], t1 = 15, p2 = [160, 0], t2 = 36, z = 0, sprocket_t = 4.2,
                           roller_color = [0.42, 0.44, 0.48, 1],
                           plate_color = [0.22, 0.23, 0.26, 1], name = "") {
    pitch = 9.525;
    r1 = frc_sprocket_pitch_r(t1, pitch);
    r2 = frc_sprocket_pitch_r(t2, pitch);
    dx = p2[0] - p1[0];
    dy = p2[1] - p1[1];
    c = sqrt(dx * dx + dy * dy);
    base_deg = atan2(dy, dx);
    a_deg = asin(_frc_clamp((r2 - r1) / c, -0.999999, 0.999999));
    span_l = sqrt(max(0.01, c * c - (r2 - r1) * (r2 - r1))) / pitch;
    arc2_l = ((180 + 2 * a_deg) / 360) * t2;
    arc1_l = ((180 - 2 * a_deg) / 360) * t1;
    total_l = 2 * span_l + arc2_l + arc1_l;
    n_links = max(6, round(total_l));
    step_l = total_l / n_links;
    z_mid = z + sprocket_t / 2;
    part_nm = name != "" ? name : str("#35 Roller Chain (", n_links, "L)");

    pts = [for (i = [0 : n_links - 1])
        _frc_chain_link_pos(i * step_l, p1, t1, r1, p2, t2, r2, pitch, base_deg, a_deg, span_l, arc2_l)];

    part(part_nm, material = "steel", process = "cots", mass_g = round(n_links * 5.8),
         vendor = "WCP/VEXpro", color = plate_color) {
        color(roller_color)
        translate([0, 0, z_mid - 2.20])
        linear_extrude(height = 4.40, convexity = 6)
            for (i = [0 : n_links - 1]) {
                translate(pts[i]) circle(d = 4.90, $fn = 16);
            }
        color(plate_color)
        for (i = [0 : n_links - 1]) {
            pa = pts[i];
            pb = pts[(i + 1) % n_links];
            is_outer = (i % 2 == 0);
            z_off = is_outer ? 3.55 : 2.35; // clears 4.2 mm sprocket faces (>= 0.25 mm gap)
            plate_t = 1.05;
            plate_w = is_outer ? 7.2 : 7.8;
            for (sz = [-1, 1]) {
                z_lo = (sz > 0) ? (z_mid + z_off) : (z_mid - z_off - plate_t);
                translate([0, 0, z_lo])
                linear_extrude(height = plate_t, convexity = 4)
                    hull() {
                        translate(pa) circle(d = plate_w, $fn = 14);
                        translate(pb) circle(d = plate_w, $fn = 14);
                    }
            }
        }
    }
}

// UHMW Chain Tensioner Slider Block (WCP-0051 / REV-21-2617 style, centered on Z = 0..h)
module frc_chain_tensioner_block(chain_no = 25) {
    is_35 = (chain_no == 35);
    len_mm = is_35 ? 38.1 : 31.75;
    w_mm = is_35 ? 19.05 : 15.875;
    h_mm = is_35 ? 12.7 : 9.525;
    part(str("#", chain_no, " Chain Tensioner Block"), material = "uhmw", process = "cots",
         mass_g = is_35 ? 32 : 24, part_number = is_35 ? "WCP-0052" : "WCP-0051",
         vendor = "WCP/REV", color = [0.95, 0.95, 0.97, 1])
    color([0.95, 0.95, 0.97, 1])
    translate([0, 0, h_mm / 2])
    linear_extrude(height = h_mm, center = true, convexity = 4)
        difference() {
            frc_rounded_rect_2d(len_mm, w_mm, r = 3.0, center = true);
            circle(d = 5.08, $fn = 20);
        }
}
