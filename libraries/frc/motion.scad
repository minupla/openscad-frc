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
module frc_spur_gear_20dp(teeth = 36, face_width_in = 0.375, bore_in = 0.5,
                          color = [0.76, 0.78, 0.80, 1], name = "") {
    pd = (teeth / 20.0) * 25.4;
    od = ((teeth + 2.0) / 20.0) * 25.4;
    rd = ((teeth - 2.5) / 20.0) * 25.4;
    fw = face_width_in * 25.4;
    af = bore_in * 25.4;
    tooth_w = 0.5 * (pd * 3.14159265 / teeth);
    part_nm = name != "" ? name : str(teeth, "T 20DP Gear");
    part(part_nm, material = "steel", process = "cots", color = color)
    color(color)
    linear_extrude(height = fw, convexity = 8)
        difference() {
            union() {
                circle(d = rd, $fn = max(24, teeth));
                for (i = [0 : teeth - 1]) {
                    rotate(i * 360 / teeth)
                        translate([rd / 2 - 0.4, -tooth_w * 0.42])
                            square([(od - rd) / 2 + 0.4, tooth_w * 0.84]);
                }
            }
            circle(d = af / cos(30), $fn = 6);
        }
}
