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
