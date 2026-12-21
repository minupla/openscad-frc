// Team / FRC Standard Units, Clearances & Compatibility Helpers
// All OpenSCAD geometry uses millimeters.

FRC_INCH = 25.4;
FRC_FOOT = 304.8;

// Standard CNC sheet / plate thicknesses (mm)
FRC_PLATE_1_16 = 1.5875;
FRC_PLATE_3_32 = 2.38125;
FRC_PLATE_1_8  = 3.175;
FRC_PLATE_3_16 = 4.7625;
FRC_PLATE_1_4  = 6.35;
FRC_PLATE_3_8  = 9.525;

// Standard hex across-flats and bearing ODs (mm)
FRC_HEX_1_2_AF = 12.7;
FRC_HEX_3_8_AF = 9.525;
FRC_BEARING_1_125_OD = 28.575;

function frc_in(inches) = inches * 25.4;
function frc_ft(feet) = feet * 304.8;
function frc_mm_to_in(mm) = mm / 25.4;

// Standard FRC fastener & rivet hole diameters (mm)
function frc_hole_dia(spec) =
    spec == "#10_close" ? 5.080 :     // 0.200" #10-32 / MAX / WCP standard
    spec == "#10_free"  ? 5.283 :     // 0.208" #10-32 free fit
    spec == "1/4_close" ? 6.528 :     // 0.257" 1/4-20 close fit
    spec == "1/4_free"  ? 6.756 :     // 0.266" 1/4-20 free fit
    spec == "5/32_rivet"? 4.064 :     // 0.160" 5/32" blind rivet
    spec == "3/16_rivet"? 4.978 :     // 0.196" (#9 drill) 3/16" blind rivet
    spec == "M3_free"   ? 3.400 :
    spec == "M4_free"   ? 4.500 :
    spec == "M5_free"   ? 5.500 :
    spec == "M6_free"   ? 6.600 :
    5.080;

// Hex bore across-flats with clearance (mm)
function frc_hex_af(nominal = 0.5, clearance = 0.15) =
    (nominal * 25.4) + clearance;

// Compatibility shim for standard unaltered OpenSCAD (OpenSCAD FRC uses native built-in part())
module part(name="", material="", density=0, process="", thickness=0, infill=0, mass_g=0, mass_lb=0,
            part_number="", vendor="", color=undef, alpha=1, exclude_from_bom=false, exclude_from_collision=false) {
    children();
}
