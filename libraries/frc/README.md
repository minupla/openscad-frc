# Bundled `libraries/frc/` Hardware & Fabrication Library

OpenSCAD FRC includes a ready-made library of parametric *FIRST* (*For Inspiration and Recognition of Science and Technology*) Robotics Competition (FRC) parts, **Commercial Off-The-Shelf (COTS)** hardware (items you buy from vendors), hole patterns, control-system envelopes, and fabrication helpers.

Include everything at once:

```scad
include <frc/all.scad>
```

Or pull in just the module you need (for example, `use <frc/motors.scad>`).

> **Stock OpenSCAD compatibility:** `units.scad` defines a passthrough `part()` helper so scripts using `libraries/frc/` still compile in regular OpenSCAD. In OpenSCAD FRC, enabling `part` (automatic with `--mcp`, or pass `--enable=part`) turns on native **Bill of Materials (BOM)**, mass / **Center of Gravity (CoG)**, collision checking, and **Computer Numerical Control (CNC)** **Drawing Exchange Format (DXF)** plate exports.

---

## Module Reference

### `units.scad` — Units, Plate Thicknesses & Fastener Clearances
Robotics hardware in North America mixes inches and millimeters (mm). Use these constants and helpers to keep every model in millimeters internally without doing mental math:
- **Key abbreviations:** **AF** (*Across Flats*) is the flat-to-flat width of a 6-sided hex shaft or nut; **OD** (*Outside Diameter*) is the outer width of a round bearing or wheel.
- Constants: `FRC_INCH` (`25.4`), `FRC_FOOT` (`304.8`), `FRC_PLATE_1_16`, `FRC_PLATE_3_32`, `FRC_PLATE_1_8`, `FRC_PLATE_3_16`, `FRC_PLATE_1_4`, `FRC_PLATE_3_8`, `FRC_HEX_1_2_AF`, `FRC_HEX_3_8_AF`, `FRC_BEARING_1_125_OD`.
- Functions: `frc_in(inches)`, `frc_ft(feet)`, `frc_mm_to_in(mm)`, `frc_hole_dia(spec)`, `frc_hex_af(nominal = 0.5, clearance = 0.15)`.
- Compatibility shim: `part(...)` (replaced by native `PartNode` metadata when the `part` feature is enabled).

### `patterns.scad` — 2D Fabrication Patterns
Cutouts and hole layouts you subtract from flat plates before extruding them to 3D:
- **Key terms:** **BCD** (*Bolt Circle Diameter*) is the diameter of an imaginary circle passing through the center of a ring of mounting bolts. An **isogrid** is a lattice of rounded triangular cutouts used to shed weight while keeping a plate stiff.
- `frc_rounded_rect_2d(w, h, r = 3.175, center = true, $fn = 24)`
- `frc_slot_2d(length, width, center = true, $fn = 24)`
- `frc_hex_bore_2d(nominal_in = 0.5, clearance = 0.15)`
- `frc_bearing_bore_2d(od = 28.575, clearance = 0.05, $fn = 64)`
- `frc_grid_holes_2d(nx, ny, pitch_x = 12.7, pitch_y = 12.7, d = 5.08, center = true, $fn = 24)`
- `frc_bolt_circle_2d(bcd = 50.8, count = 4, d = 5.08, start_angle = 45, $fn = 24)`
- `frc_isogrid_2d(region_w, region_h, pitch = 38.1, web = 6.35, fillet_r = 3.175, $fn = 20)`

### `tubing.scad` — Box Tubing & Gusset Plates
Hollow aluminum frame tubing (with optional 0.5 in / 12.7 mm hole grids) and **gusset plates** (flat aluminum plates bolted or riveted across joints to strengthen corners):
- `frc_box_tube(profile = "2x1", length = 508, wall = 3.175, holes = true, hole_pitch = 12.7, hole_d = 5.08, name = "", color = [0.75, 0.77, 0.79, 1])` — supports `"1x1"`, `"2x1"`, `"1.5x1.5"`, and `"2x2"`.
- `frc_gusset_plate(kind = "90_corner", thickness = 3.175, leg_x = 76.2, leg_y = 76.2, pitch = 25.4, hole_d = 5.08, name = "", material = "6061-Al", color = [0.85, 0.87, 0.89, 1])` — supports `"L"`, `"T"`, `"90_corner"`, and `"45_angle"`.

### `motors.scad` — Brushless DC Motors & Mount Cutouts
Standard FRC **brushless Direct Current (DC) motors** and matching mounting hole patterns (verified against WCP, CTRE, VEXpro, and REV Robotics datasheets). Each motor's mounting face sits at `Z = 0`, its body extends along `-Z`, and its pilot boss and output shaft point along `+Z`. The `pilot_d` cutout clears the raised center alignment lip (*pilot boss*) on the motor face so the shaft stays centered.
- `frc_motor_mount_2d(pilot_d = 19.2, bcd = 50.8, bolts = 4, bolt_d = 5.08, start_angle = 45)`
- `frc_motor_kraken_x60(color = ...)` / `frc_kraken_x60_mount_2d()` — WCP-0940 (60 × 75 mm, 544 g, 2.00" BCD, 8 mm SplineXS shaft)
- `frc_motor_kraken_x44(color = ...)` / `frc_kraken_x44_mount_2d()` — WCP-0941 (44 × 75 mm, 340 g, 1.375" BCD, 8 mm SplineXS shaft)
- `frc_motor_falcon_500(color = ...)` / `frc_falcon_500_mount_2d()` — 217-6515 (60 × 81 mm, 500 g, 2.00" BCD, 14T 20DP spline)
- `frc_motor_neo(color = ...)` / `frc_neo_mount_2d()` — REV-21-1650 (60 × 58.25 mm, 425 g, 4-bolt 2.00" CIM BCD)
- `frc_motor_neo_vortex(color = ...)` / `frc_neo_vortex_mount_2d()` — REV-21-1652 (60 × 79.7 mm docked, 445 g, 4-bolt 2.00" BCD)
- `frc_motor_neo_550(color = ...)` / `frc_neo_550_mount_2d()` — REV-21-1651 (36 × 44.5 mm, 142 g, 25 mm 2× M3 BCD)

### `motion.scad` — Bearings, Shafts, Spacers, Wheels, Pulleys & Gears
Power-transmission parts that spin and transfer force from motors to wheels or rollers:
- **Key terms:** A **flanged bearing** is a ball bearing with a thin outer lip so it cannot push all the way through a plate. **Hex shaft** transmits torque without needing a separate key or pin. **HTD 5M** (*High Torque Drive*, 5 mm tooth spacing) is a common timing-belt tooth profile. **20 DP** (*20 Diametral Pitch*) describes a gear with 20 teeth per inch of pitch diameter — only gears with the same DP mesh properly.
- `frc_flanged_hex_bearing(bore_in = 0.5, od_in = 1.125, width = 7.9375, ...)` — flange seat at `Z = 0`, flange along `-Z`, barrel along `+Z` (use `mirror([0, 0, 1])` at `Z = thickness` to press in from the `+Z` face).
- `frc_hex_shaft(length = 254, nominal_in = 0.5, hollow = true, bore_d = 5.105, ...)`
- `frc_hex_spacer(length_in = 1.0, od_in = 0.75, bore_in = 0.5, ...)`
- `frc_wheel(od_in = 4.0, width_in = 1.0, bore_in = 0.5, tire_color = [0.16, 0.16, 0.18, 1], ...)`
- `frc_htd5m_pulley(teeth = 24, width_mm = 15.0, bore_in = 0.5, flanged = true, ...)`
- `frc_spur_gear_20dp(teeth = 36, face_width_in = 0.375, bore_in = 0.5, ...)`
- **Sprockets & roller chain:** A **sprocket** is a toothed wheel that pulls a **roller chain**. **ANSI** (*American National Standards Institute*) **`#25` roller chain** uses `1/4"` (`6.35 mm`) spacing between links and is the most common FRC chain size.
  - `frc_sprocket_pitch_r(teeth, pitch = 6.35)` — pitch circle radius in mm
  - `frc_chain_center_dist(t1, t2, links, pitch = 6.35)` — exact axle-to-axle distance (mm) for an integer link count
  - `frc_chain_sprocket1_angle(p1, t1, p2, t2, pitch = 6.35)` / `frc_chain_sprocket2_angle(...)` — tooth-valley alignment angles (degrees)
  - `frc_sprocket_25(teeth = 15, bore_type = "hex", bore_in = 0.5, bore_mm = 8.15, thickness = 2.8, hub_h = 0, phase_deg = 0, lightening_holes = true, ...)`
  - `frc_roller_chain_25(p1, t1, p2, t2, z = 0, sprocket_t = 2.8, ...)` — closed roller chain loop with alternating inner and outer link sideplates

### `fasteners.scad` — Common FRC Hardware
Standard bolts, locknuts, and rivets. Screw head seats rest at `Z = 0`, shanks extend along `+Z`, and heads sit along `-Z`:
- **Fastener abbreviations:**
  - **`#10-32` / `1/4-20`**: Unified inch screw sizes (diameter gauge/inches followed by threads per inch).
  - **SHCS** (*Socket Head Cap Screw*): Strong screw with a tall cylindrical hex-wrench (Allen) head.
  - **BHCS** (*Button Head Cap Screw*): Low-profile screw with a rounded Allen head, useful where clearance is tight.
  - **Nylock**: Locknut with a built-in nylon ring that grips threads so robot vibration does not shake it loose.
  - **Blind Rivet** (*"pop" rivet*): Permanent fastener installed from just one side of hollow box tubing.
- `frc_shcs_10_32(length_in = 0.75)`
- `frc_bhcs_10_32(length_in = 0.5)`
- `frc_shcs_1_4_20(length_in = 1.0)`
- `frc_nylock_10_32(color = [0.76, 0.78, 0.80, 1])`
- `frc_nylock_1_4_20(color = [0.76, 0.78, 0.80, 1])`
- `frc_blind_rivet(dia_in = 0.1875, grip_max_in = 0.25)`
- `frc_motor_bolts(bcd = 50.8, bolts = 4, start_angle = 45, plate_t = 3.175, length_in = 0.375, style = "bhcs")` — ring of `#10-32` motor mounting screws seated on the `+Z` plate face

### `electronics.scad` — Control System Envelopes
Sized and weighed 3D boxes matching the real mounting footprint of core FRC electronics (origin centered at `Z = 0`). Use these to reserve space and prevent collisions with moving mechanisms:
- **Key abbreviations:** **NI** (*National Instruments*), **PDH** (*Power Distribution Hub*), **SLA** (*Sealed Lead-Acid* 12-volt battery), **CTRE** (*Cross The Road Electronics*), **IMU** (*Inertial Measurement Unit* — a gyroscope/accelerometer sensor that tracks which way the robot faces for field-oriented driving), and **CAN** (*Controller Area Network* — the two-wire daisy-chain bus connecting motor controllers and sensors).
- `frc_roborio2()` — NI roboRIO 2.0 main robot controller (146 × 143 × 35 mm, 335 g)
- `frc_rev_pdh()` — REV Robotics Power Distribution Hub (225.4 × 111.1 × 39.7 mm, 517 g)
- `frc_battery()` — Standard 12 V, 18 Ah (amp-hour) SLA robot battery (181 × 76.2 × 167 mm, ~13 lb / 5,897 g)
- `frc_spark_max()` — REV SPARK MAX motor controller (70.0 × 35.0 × 25.5 mm, 113 g)
- `frc_spark_flex()` — REV SPARK Flex dockable motor controller (60.0 × 47.7 × 28.2 mm with 16.5 mm through-bore, ~130 g)
- `frc_pigeon2()` — CTRE Pigeon 2.0 IMU heading sensor (45.0 × 45.0 × 13.0 mm, 30 g)
- `frc_canivore()` — CTRE CANivore high-speed CAN FD adapter (55.1 × 39.4 × 19.3 mm, 33 g)
- `frc_limelight()` / `frc_limelight3()` — Limelight 3 vision camera (80.6 × 49.0 × 29.5 mm, 77 g)
- `frc_limelight4()` — Limelight 4 vision camera (95.7 × 95.7 × 22.3 mm, 136 g)

### `banner.scad` — *FIRST* Blue Banner
- Constant: `FRC_BANNER_BLUE` (`[0.059, 0.294, 0.796, 1.0]`, `#0f4bcb`).
- `frc_blue_banner(width = 620, cable_height = 600, ...)` — standalone Blue Banner in the XZ plane with its swallowtail notch and 4-color *FIRST* icon.

### `rebels.scad` — Team 2702 Rebels Presets & Bumper Helper
An example team-specific wrapper showing how any FRC team can store its own part numbers, colors, and bumper geometry on top of `libraries/frc/`:
- Palette: `REBELS_RED`, `REBELS_BLACK`, `REBELS_WHITE`, `REBELS_ALUMINUM`, `REBELS_POLYCARBONATE`.
- Presets: `reb_0001_bearing(...)`, `reb_0005_hex_spacer(...)`, `reb_0008_htd5m_pulley(...)`, `reb_0010_gear_20dp(...)`.
- Bumper envelope: `frc_bumper_segment(length = 762, alliance = "red", name = "Bumper Segment")`.
