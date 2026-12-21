# Bundled `libraries/frc/` COTS & Fabrication Library

OpenSCAD FRC bundles parametric FIRST Robotics Competition parts, hole patterns, electronics envelopes, and fabrication helpers right out of the box.

Include everything at once:

```scad
include <frc/all.scad>
```

Or include/use focused modules individually (e.g., `use <frc/motors.scad>`).

> **Stock OpenSCAD compatibility:** `units.scad` defines a passthrough `part()` compatibility shim so scripts using `libraries/frc/` still compile in unmodified upstream OpenSCAD. In OpenSCAD FRC, enabling `part` (automatic in `--mcp` mode or via `--enable=part`) unlocks native BOM, mass/CoG, collision, and CNC plate DXF support.

---

## Module Reference

### `units.scad` — Units, Plate Thicknesses & Fastener Clearances
- Constants: `FRC_INCH` (`25.4`), `FRC_FOOT` (`304.8`), `FRC_PLATE_1_16`, `FRC_PLATE_3_32`, `FRC_PLATE_1_8`, `FRC_PLATE_3_16`, `FRC_PLATE_1_4`, `FRC_PLATE_3_8`, `FRC_HEX_1_2_AF`, `FRC_HEX_3_8_AF`, `FRC_BEARING_1_125_OD`.
- Functions: `frc_in(inches)`, `frc_ft(feet)`, `frc_mm_to_in(mm)`, `frc_hole_dia(spec)`, `frc_hex_af(nominal = 0.5, clearance = 0.15)`.
- Compatibility shim: `part(...)` (overridden by native `PartNode` when `part` feature is enabled).

### `patterns.scad` — 2D Fabrication Patterns
- `frc_rounded_rect_2d(w, h, r = 3.175, center = true, $fn = 24)`
- `frc_slot_2d(length, width, center = true, $fn = 24)`
- `frc_hex_bore_2d(nominal_in = 0.5, clearance = 0.15)`
- `frc_bearing_bore_2d(od = 28.575, clearance = 0.05, $fn = 48)`
- `frc_grid_holes_2d(nx, ny, pitch_x = 12.7, pitch_y = 12.7, d = 5.08, center = true, $fn = 24)`
- `frc_bolt_circle_2d(bcd = 50.8, count = 4, d = 5.08, start_angle = 45, $fn = 24)`
- `frc_isogrid_2d(region_w, region_h, pitch = 38.1, web = 6.35, fillet_r = 3.175, $fn = 20)`

### `tubing.scad` — Box Tubing & Gusset Plates
- `frc_box_tube(profile = "2x1", length = 508, wall = 3.175, holes = true, hole_pitch = 12.7, hole_d = 5.08, name = "", color = [0.75, 0.77, 0.79, 1])` — supports `"1x1"`, `"2x1"`, `"1.5x1.5"`, and `"2x2"`.
- `frc_gusset_plate(kind = "90_corner", thickness = 3.175, leg_x = 76.2, leg_y = 76.2, pitch = 25.4, hole_d = 5.08, name = "", material = "6061-Al", color = [0.85, 0.87, 0.89, 1])` — supports `"L"`, `"T"`, `"90_corner"`, and `"45_angle"`.

### `motors.scad` — Brushless Motors & Mount Cutouts
Mounting face at `Z = 0`, body extends along `-Z`, shaft along `+Z`:
- `frc_motor_mount_2d(pilot_d = 19.2, bcd = 50.8, bolts = 4, bolt_d = 5.08, start_angle = 45)`
- `frc_motor_kraken_x60(color = ...)` / `frc_kraken_x60_mount_2d()`
- `frc_motor_kraken_x44(color = ...)` / `frc_kraken_x44_mount_2d()`
- `frc_motor_falcon_500(color = ...)`
- `frc_motor_neo(color = ...)` / `frc_neo_mount_2d()`
- `frc_motor_neo_vortex(color = ...)`
- `frc_motor_neo_550(color = ...)` / `frc_neo_550_mount_2d()`

### `motion.scad` — Bearings, Shafts, Spacers, Wheels, Pulleys & Gears
- `frc_flanged_hex_bearing(bore_in = 0.5, od_in = 1.125, width = 7.9375, ...)`
- `frc_hex_shaft(length = 254, nominal_in = 0.5, hollow = true, bore_d = 5.105, ...)`
- `frc_hex_spacer(length_in = 1.0, od_in = 0.75, bore_in = 0.5, ...)`
- `frc_wheel(od_in = 4.0, width_in = 1.0, bore_in = 0.5, tire_color = [0.16, 0.16, 0.18, 1], ...)`
- `frc_htd5m_pulley(teeth = 24, width_mm = 15.0, bore_in = 0.5, flanged = true, ...)`
- `frc_spur_gear_20dp(teeth = 36, face_width_in = 0.375, bore_in = 0.5, ...)`

### `fasteners.scad` — Common FRC Hardware
Head seat at `Z = 0`, shank along `+Z`, head along `-Z`:
- `frc_shcs_10_32(length_in = 0.75)`
- `frc_bhcs_10_32(length_in = 0.5)`
- `frc_shcs_1_4_20(length_in = 1.0)`
- `frc_nylock_10_32(color = [0.76, 0.78, 0.80, 1])`
- `frc_nylock_1_4_20(color = [0.76, 0.78, 0.80, 1])`
- `frc_blind_rivet(dia_in = 0.1875, grip_max_in = 0.25)`

### `electronics.scad` — Control System Envelopes
Origin at center of mounting footprint (`Z = 0`):
- `frc_roborio2()` — NI roboRIO 2.0 (143 × 146 × 35 mm, 295 g)
- `frc_rev_pdh()` — REV Power Distribution Hub (225.4 × 111.1 × 39.7 mm, 517 g)
- `frc_battery()` — Standard 12V 18Ah SLA Battery (181 × 77 × 167 mm, ~13 lb / 5897 g)
- `frc_spark_max()` — REV SPARK MAX (66.5 × 31.8 × 22.8 mm, 113 g)
- `frc_spark_flex()` — REV SPARK Flex (66.5 × 31.8 × 19 mm, 88 g)
- `frc_pigeon2()` — CTRE Pigeon 2.0 IMU (44 × 44 × 12 mm, 23 g)
- `frc_canivore()` — CTRE CANivore (48 × 30 × 14 mm, 32 g)
- `frc_limelight()` — Limelight 3 / 4 Vision Camera (79 × 52 × 31 mm, 130 g)

### `banner.scad` — FIRST Blue Banner
- Constant: `FRC_BANNER_BLUE` (`[0.059, 0.294, 0.796, 1.0]`, `#0f4bcb`).
- `frc_blue_banner(width = 620, cable_height = 600, ...)` — standalone Blue Banner in the XZ plane with swallowtail notch and 4-color FIRST icon.

### `rebels.scad` — Team 2702 Rebels Presets & Bumper Helper
Reference team library showing how any team can wrap `libraries/frc/` with their own part numbers and palette:
- Palette: `REBELS_RED`, `REBELS_BLACK`, `REBELS_WHITE`, `REBELS_ALUMINUM`, `REBELS_POLYCARBONATE`.
- Presets: `reb_0001_bearing(...)`, `reb_0005_hex_spacer(...)`, `reb_0008_htd5m_pulley(...)`, `reb_0010_gear_20dp(...)`.
- Bumper envelope: `frc_bumper_segment(length = 762, alliance = "red", name = "Bumper Segment")`.
