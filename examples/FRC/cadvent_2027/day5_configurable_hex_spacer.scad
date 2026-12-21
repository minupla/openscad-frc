// CADvent 2027 - Day 5: Configurable Hex Spacer
// Material: PETG (density: 1.301 g/cm^3 / 0.047 lb/in^3)
// PDF Ref (default 4.000", offset 0, OD 0.750"):
//   Volume = 0.891 in^3 (14.6 cm^3), Mass = 0.042 lb (18.99 g), SA = 16.84 in^2 (108.64 cm^2)

IN = 25.4;
$fn = 128;

/* [Configuration 1 - Spacer Length] */
spacer_length_in = 4.000; // [0.0625:0.0625:4.0]

/* [Configuration 2 - Hex Offset] */
hex_offset_in = 0.000; // [-0.01:0.001:0.01]

/* [Feature Variables] */
spacer_od_in = 0.750;
base_hex_af_in = 0.503;

// Derived formula
hex_af_in = base_hex_af_in + 2 * hex_offset_in;
hex_circum_r_in = (hex_af_in / 2) / cos(30);

module day5_configurable_hex_spacer() {
  color([0.18, 0.56, 0.52])
    linear_extrude(height = spacer_length_in * IN, convexity = 4)
      difference() {
        circle(d = spacer_od_in * IN);
        circle(r = hex_circum_r_in * IN, $fn = 6);
      }
}

day5_configurable_hex_spacer();
