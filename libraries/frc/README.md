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
- **Key terms:** **BCD** (*Bolt Circle Diameter*) is the diameter of an imaginary circle passing through the center of a ring of mounting bolts. An **isogrid** is a lattice of rounded triangular cutouts used to shed weight while keeping a plate stiff. **MAXSpline** is REV Robotics' 6-lobe spline bore sized to hold standard `1.125"` bearings or transmit high torque. **RSL** (*Robot Signal Light*) is the mandatory orange blinking beacon that shows when a robot is enabled.
- `frc_rounded_rect_2d(w, h, r = 3.175, center = true, $fn = 24)`
- `frc_slot_2d(length, width, center = true, $fn = 24)`
- `frc_hex_bore_2d(nominal_in = 0.5, clearance = 0.15)`
- `frc_bearing_bore_2d(od = 28.575, clearance = 0.05, $fn = 64)`
- `frc_grid_holes_2d(nx, ny, pitch_x = 12.7, pitch_y = 12.7, d = 5.08, center = true, $fn = 24)`
- `frc_bolt_circle_2d(bcd = 50.8, count = 4, d = 5.08, start_angle = 45, $fn = 24)`
- `frc_maxspline_bore_2d(clearance = 0.15)` — REV ION MAXSpline 6-lobe bore (`1.125"` center circle + 6 keyways)
- `frc_rsl_hole_2d(clearance = 0.3)` — `22.5 mm` panel cutout for the Allen-Bradley 855PB RSL
- `frc_isogrid_2d(region_w, region_h, pitch = 38.1, web = 6.35, fillet_r = 3.175, $fn = 20)`

### `tubing.scad` — Box Tubing & Gusset Plates
Hollow aluminum frame tubing (with optional 0.5 in / 12.7 mm hole grids) and **gusset plates** (flat aluminum plates bolted or riveted across joints to strengthen corners):
- `frc_box_tube(profile = "2x1", length = 508, wall = 3.175, holes = true, hole_pitch = 12.7, hole_d = 5.08, name = "", color = [0.75, 0.77, 0.79, 1])` — supports `"1x1"`, `"2x1"`, `"1.5x1.5"`, and `"2x2"`.
- `frc_gusset_plate(kind = "90_corner", thickness = 3.175, leg_x = 76.2, leg_y = 76.2, pitch = 25.4, hole_d = 5.08, name = "", material = "6061-Al", color = [0.85, 0.87, 0.89, 1])` — supports `"L"`, `"T"`, `"90_corner"`, and `"45_angle"`.

### `motors.scad` — Brushless & Brushed Motors, Servos & Mount Cutouts
Standard FRC **brushless and brushed Direct Current (DC) motors**, hobby servos, and matching mounting hole patterns (verified against WCP, CTRE, VEXpro, AndyMark, and REV Robotics datasheets). Each motor's mounting face sits at `Z = 0`, its body extends along `-Z`, and its pilot boss and output shaft point along `+Z`. The `pilot_d` cutout clears the raised center alignment lip (*pilot boss*) on the motor face so the shaft stays centered.
- `frc_motor_mount_2d(pilot_d = 19.2, bcd = 50.8, bolts = 4, bolt_d = 5.08, start_angle = 45)`
- `frc_motor_kraken_x60(color = ...)` / `frc_kraken_x60_mount_2d()` — WCP-0940 (60 × 75 mm, 544 g, 2.00" BCD, 8 mm SplineXS shaft)
- `frc_motor_kraken_x44(color = ...)` / `frc_kraken_x44_mount_2d()` — WCP-0941 (44 × 75 mm, 340 g, 1.375" BCD, 8 mm SplineXS shaft)
- `frc_motor_falcon_500(color = ...)` / `frc_falcon_500_mount_2d()` — 217-6515 (60 × 81 mm, 500 g, 2.00" BCD, 14T 20DP spline)
- `frc_motor_neo(color = ...)` / `frc_neo_mount_2d()` — REV-21-1650 (60 × 58.25 mm, 425 g, 4-bolt 2.00" CIM BCD)
- `frc_motor_neo_vortex(color = ...)` / `frc_neo_vortex_mount_2d()` — REV-21-1652 (60 × 79.7 mm docked, 445 g, 4-bolt 2.00" BCD)
- `frc_motor_neo_550(color = ...)` / `frc_neo_550_mount_2d()` — REV-21-1651 (36 × 44.5 mm, 142 g, 25 mm 2× M3 BCD)
- `frc_motor_neo2(color = ...)` / `frc_neo2_mount_2d()` — REV-21-1653 (49.3 × 48.0 mm, 364 g, 4-bolt 2.00" BCD, 15T spline shaft)
- `frc_motor_cim(color = ...)` / `frc_cim_mount_2d()` — `am-0255` 2.5" brushed CIM (63.5 × 109.5 mm, 1,279 g, 2.00" BCD)
- `frc_motor_minicim(color = ...)` / `frc_minicim_mount_2d()` — `217-3371` MiniCIM (63.5 × 85.0 mm, 980 g, 2.00" BCD)
- `frc_motor_775pro(color = ...)` / `frc_motor_redline(color = ...)` / `frc_775_mount_2d()` — `217-4347` / `am-3775a` (44.3 × 66.7 mm, 363 g, 29 mm 2× M4 BCD)
- `frc_servo_standard(horn_angle_deg = 0)` — standard servo (`REV-41-1097` / Hitec HS-322HD, 40.4 × 20.0 × 38.0 mm, 55 g)
- `frc_servo_micro(horn_angle_deg = 0)` — SG90 micro servo (22.5 × 12.0 × 22.8 mm, 9 g)

### `gearboxes.scad` — Modular Planetary Gearboxes
Stackable **planetary gearboxes** that slow a fast motor down to multiply its turning force (*torque*). Each gearbox aligns its output mounting face at `Z = 0`, housing along `-Z`, and pilot boss / hex output shaft along `+Z`:
- `frc_maxplanetary(stages = 2, output_len_in = 1.5)` / `frc_maxplanetary_mount_2d()` — REV MAXPlanetary (`REV-25-2109`, `50.8 × 50.8 mm`, `38.1 + 12.7 mm/stage`, `288 + 140 g/stage`)
- `frc_ultraplanetary(stages = 2, output_len_in = 1.0)` / `frc_ultraplanetary_mount_2d()` — REV UltraPlanetary (`REV-41-1600`, `36 × 36 mm`, `24.0 + 10.2 mm/stage`, `67 + 35 g/stage`, `3/8"` hex output)
- `frc_planetary_x(stages = 2, output_len_in = 0)` / `frc_planetary_x_mount_2d()` — WCP PlanetaryX (`WCP-1476`, `63.5 × 50.8 mm`, `25.4 + 19.05 mm/stage`, `230 + 172 g/stage`, female `1/2"` hex socket or optional shaft)
- `frc_versaplanetary(stages = 2, output_len_in = 1.5)` / `frc_versaplanetary_mount_2d()` — VEXpro VersaPlanetary v2 (`217-2625`, `40.6 × 40.6 mm`, `33.0 + 15.5 mm/stage`, `163 + 65 g/stage`)
- `frc_sport_gearbox(stages = 2, output_len_in = 1.5)` / `frc_sport_gearbox_mount_2d()` — AndyMark 57 Sport (`57.2 × 57.2 mm`, `61.0 + 13.0 mm/extra stage`, `345 + 95 g/extra stage`)

### `swerve.scad` — Complete Swerve Drive Modules
Drop-in envelopes for popular **swerve drive** modules — steerable corner wheel pods that let a robot drive sideways, spin in place, or glide diagonally. Each module centers its steering axis at `[0, 0]`, places its frame-bottom mounting datum at `Z = 0`, and rotates the wheel fork by `wheel_angle_deg`:
- **Key acronym:** **SDS** (*Swerve Drive Specialties*) designs the MK4i and MK5n swerve modules.
- `frc_swerve_maxswerve_3in(wheel_angle_deg = 0, include_motors = true)` / `frc_maxswerve_mount_2d()` — REV 3in MAXSwerve (`REV-21-3005`, `100.5 × 100.5 mm` body, `133.1 mm` corner tabs, `1,720 g` w/ motors / `1,153 g` bare)
- `frc_swerve_sds_mk5n(variant = "A", wheel_angle_deg = 0, include_motors = true)` / `frc_sds_mk5n_mount_2d()` — SDS MK5n-A / mirrored MK5n-B (`127 × 190.5 mm` nylon housing, `4"` wheel, `2,676 g` w/ motors / `1,790 g` bare)
- `frc_swerve_sds_mk4i(wheel_angle_deg = 0, include_motors = true)` / `frc_sds_mk4i_mount_2d()` — SDS MK4i (`108 × 108 mm` billet corner housing, `4"` wheel, `2,720 g` w/ motors / `1,680 g` bare)

### `motion.scad` — Bearings, Shafts, Collars, Wheels, Pulleys, Belts, Chains & Gears
Power-transmission parts that spin and transfer force from motors to wheels or rollers:
- **Key terms:** A **flanged bearing** is a ball bearing with a thin outer lip so it cannot push all the way through a plate. **Hex shaft** transmits torque without needing a separate key or pin. **HTD 5M** (*High Torque Drive*, 5 mm pitch) and **GT2 3M** (*Gates Tooth 2*, 3 mm pitch) are common timing-belt tooth profiles. **DP** (*Diametral Pitch*, such as `10 DP`, `20 DP`, or `32 DP`) counts gear teeth per inch of pitch diameter — only gears with the same DP mesh properly. **Shore A durometer** rates rubber softness (for example, `35A` green compliant wheels squish easily to grip game pieces; `60A`–`80A` are firmer). **UHMW** (*Ultra-High-Molecular-Weight polyethylene*) is a slippery wear-resistant plastic used for chain tensioner blocks.
- **Bearings & cam followers:**
  - `frc_flanged_hex_bearing(bore_in = 0.5, od_in = 1.125, width = 7.9375, ...)` — flange seat at `Z = 0`, flange along `-Z`, barrel along `+Z` (use `mirror([0, 0, 1])` at `Z = thickness` to press in from the `+Z` face)
  - `frc_radial_bearing(id_mm, od_mm, width_mm, flanged = false, ...)` — generic round-bore bearing helper
  - `frc_bearing_r188_flanged()` (`FR188ZZ`), `frc_bearing_r6_flanged()` (`FR6ZZ` / `am-0028`), `frc_bearing_r8_flanged()` (`FR8ZZ` / `am-0030`)
  - `frc_xcontact_bearing(id_in = 3.5, od_in = 4.0, width_in = 0.25)` — thin-section turret ring bearing (`TTB-0003`)
  - `frc_lazy_susan_bearing(od_in = 10.0, id_in = 7.25, height_mm = 8.5)` — turntable bearing ring
  - `frc_cam_follower_kr16()` — `CF6/KR16` roller bearing with threaded M6 stud (used as elevator stage guides)
- **Shafts, spacers, collars & MAXSpline:**
  - `frc_hex_shaft(length = 254, nominal_in = 0.5, hollow = true, bore_d = 5.105, ...)`
  - `frc_hex_spacer(length_in = 1.0, od_in = 0.75, bore_in = 0.5, ...)`
  - `frc_hex_shaft_collar(bore_in = 0.5, od_in = 0, width_in = 0.375, ...)` — clamping collar that keeps parts from sliding off a hex shaft
  - `frc_maxspline_shaft(length = 254)` — hollow REV ION MAXSpline shaft (`REV-21-2520`)
  - `frc_maxspline_collar()` — clamping MAXSpline collar (`REV-21-2581`)
- **Wheels, intake rollers, springs & cable track:**
  - `frc_wheel(od_in = 4.0, width_in = 1.0, bore_in = 0.5, ...)` — Stealth / Colson / traction wheel
  - `frc_compliant_wheel(od_in = 4.0, width_in = 1.0, bore_type = "hex", bore_in = 0.5, durometer = 35)` — flexible ribbed intake wheel (`"hex"` or `"maxspline"` bore)
  - `frc_sushi_roller(od_in = 1.625, length_in = 2.0, bore_in = 0.5)` — AndyMark `am-4541` ribbed intake roller
  - `frc_stub_roller(od_in = 1.25, length_in = 12.0, shaft_od_in = 0.5)` — WCP dead-axle roller tube (`WCP-1742`)
  - `frc_constant_force_spring(od_mm = 30.0, width_mm = 19.05, wall_mm = 4.0)` — elevator counterbalance coil (`9293K118`)
  - `frc_cable_carrier(straight_mm = 200, bend_r_mm = 38.0, width_mm = 22.0, height_mm = 15.0)` — Igus moving-wire drag-chain U-loop
- **Pulleys & closed-loop timing belts:**
  - `frc_htd5m_pulley(teeth = 24, width_mm = 15.0, bore_in = 0.5, flanged = true, ...)`
  - `frc_gt2_3m_pulley(teeth = 24, width_mm = 9.0, bore_in = 0.5, flanged = true, ...)`
  - `frc_belt_center_dist(t1, t2, belt_teeth, pitch_mm = 5.0)` — exact pulley center-to-center distance (mm) for an off-the-shelf belt tooth count
  - `frc_timing_belt(p1, t1, p2, t2, pitch_mm = 5.0, width_mm = 15.0, z = 0, ...)` — closed-loop timing belt envelope
- **Spur & bevel gears:**
  - `frc_spur_gear(teeth = 36, dp = 20, face_width_in = 0.375, bore_type = "hex", bore_in = 0.5, bore_mm = 8.0, pocketed = false, ...)`
  - `frc_spur_gear_20dp(...)`, `frc_spur_gear_32dp(...)`, `frc_spur_gear_10dp(...)` — shorthand helpers for common FRC gear pitches
  - `frc_bevel_gear(teeth = 36, dp = 20, face_width_in = 0.375, bore_in = 0.5)` — 45° conical bevel gear envelope
- **Sprockets, roller chain & tensioners:** A **sprocket** is a toothed wheel that pulls a **roller chain**. **ANSI** (*American National Standards Institute*) **`#25`** uses `1/4"` (`6.35 mm`) spacing between links; heavier **`#35`** uses `3/8"` (`9.525 mm`) spacing for high-load drives.
  - `frc_sprocket_pitch_r(teeth, pitch = 6.35)` — pitch circle radius in mm
  - `frc_chain_center_dist(t1, t2, links, pitch = 6.35)` — exact axle-to-axle distance (mm) for an integer link count (pass `pitch = 9.525` for `#35` chain)
  - `frc_chain_sprocket1_angle(p1, t1, p2, t2, pitch = 6.35)` / `frc_chain_sprocket2_angle(...)` — tooth-valley alignment angles (degrees)
  - `frc_sprocket_25(...)` / `frc_roller_chain_25(...)` — ANSI `#25` sprocket & closed roller chain loop
  - `frc_sprocket_35(...)` / `frc_roller_chain_35(...)` — ANSI `#35` heavy-duty sprocket & closed roller chain loop
  - `frc_chain_tensioner_block(chain_no = 25)` — UHMW slider block (`WCP-0051` / `WCP-0052`)

### `fasteners.scad` — Common FRC Hardware
Standard bolts, locknuts, and rivets. Screw head seats rest at `Z = 0`, shanks extend along `+Z`, and heads sit along `-Z`:
- **Fastener abbreviations:**
  - **`#10-32` / `1/4-20`**: Unified inch screw sizes (diameter gauge/inches followed by threads per inch).
  - **SHCS** (*Socket Head Cap Screw*): Strong screw with a tall cylindrical hex-wrench (Allen) head.
  - **BHCS** (*Button Head Cap Screw*): Low-profile screw with a rounded Allen head, useful where clearance is tight.
  - **FHCS** (*Flat Head Cap Screw*): Tapered countersunk screw that sits flush with a plate face.
  - **Nylock**: Locknut with a built-in nylon ring that grips threads so robot vibration does not shake it loose.
  - **Blind Rivet** (*"pop" rivet*): Permanent fastener installed from just one side of hollow box tubing.
  - **Rivnut / Heat-Set Insert**: Threaded anchors installed into thin tubing (rivnut) or melted into 3D prints (brass heat-set insert) so bolts can be removed repeatedly.
- `frc_shcs_10_32(length_in = 0.75)` / `frc_bhcs_10_32(length_in = 0.5)` / `frc_fhcs_10_32(length_in = 0.5)`
- `frc_shcs_1_4_20(length_in = 1.0)` / `frc_bhcs_1_4_20(length_in = 0.75)` / `frc_fhcs_1_4_20(length_in = 0.75)`
- `frc_hex_bolt_3_8_16(length_in = 1.25)` / `frc_nylock_3_8_16()` / `frc_shoulder_bolt_3_8(shoulder_len_in = 1.5)`
- `frc_shcs_m3(length_mm = 12)` / `frc_bhcs_m3(length_mm = 8)` / `frc_shcs_m4(length_mm = 14)`
- `frc_nylock_10_32(...)` / `frc_nylock_1_4_20(...)` / `frc_blind_rivet(dia_in = 0.1875, grip_max_in = 0.25)`
- `frc_flat_washer(size = "1/4")` / `frc_round_spacer(length_in, id_in, od_in)` / `frc_clip_spacer(length_in, bore_in, hex_bore)` / `frc_hex_standoff(length_in, thread)`
- `frc_rivnut(thread = "1/4-20")` / `frc_heat_set_insert(thread = "#10-32")` / `frc_tube_nut_1_1()` / `frc_quick_release_pin(dia_in, grip_in)` / `frc_wire_grommet(panel_hole_in, panel_t_in)`
- `frc_motor_bolts(bcd = 50.8, bolts = 4, start_angle = 45, plate_t = 3.175, length_in = 0.375, style = "bhcs")` — ring of `#10-32` motor mounting screws seated on the `+Z` plate face

### `electronics.scad` — Control System, Sensors & Vision Envelopes
Sized and weighed 3D boxes matching the real mounting footprint of core FRC electronics (origin centered at `Z = 0`). Use these to reserve space and prevent collisions with moving mechanisms:
- **Key abbreviations:** **NI** (*National Instruments*), **PDH** (*Power Distribution Hub*), **PDP** (*Power Distribution Panel*), **VRM** (*Voltage Regulator Module* — steps 12 V down to steady 12 V/5 V power for radios and sensors), **SLA** (*Sealed Lead-Acid* 12-volt battery), **RSL** (*Robot Signal Light*), **CTRE** (*Cross The Road Electronics*), **IMU** (*Inertial Measurement Unit* — gyroscope/accelerometer that tracks robot heading for field-oriented driving), **CAN** (*Controller Area Network* — two-wire bus connecting controllers and sensors), **SPDT** (*Single-Pole Double-Throw* limit switch), and **ToF** (*Time-of-Flight* laser distance sensor).
- **Core control & power:** `frc_roborio2()`, `frc_rev_pdh()`, `frc_ctre_pdp2()`, `frc_ctre_pdp()`, `frc_ctre_vrm()`, `frc_vh109_radio()`, `frc_main_breaker_120a()`, `frc_rsl()`, `frc_battery()` (alias `frc_frc_battery()`)
- **Motor controllers & CAN bridge:** `frc_spark_max()`, `frc_spark_flex()`, `frc_talon_fxs()`, `frc_talon_srx()`, `frc_victor_spx()`, `frc_canivore()`
- **Sensors & encoders:** `frc_pigeon2()`, `frc_rev_through_bore_encoder(bore_in = 0.5)`, `frc_cancoder()`, `frc_micro_limit_switch(lever = true)`, `frc_tof_sensor()`
- **Vision & coprocessors:** `frc_limelight()` / `frc_limelight3()`, `frc_limelight4()`, `frc_raspberry_pi4()`, `frc_rpi_camera_module()`, `frc_jetson_orin_nano()`

### `pneumatics.scad` — Air Systems & Cylinders
Compressed-air hardware rated up to `120 PSI` (*Pounds per Square Inch*) for pushing latches, pistons, and shifting gearboxes:
- **Key acronyms:** **PH** (*Pneumatic Hub* by REV Robotics), **PCM** (*Pneumatics Control Module* by CTRE).
- `frc_rev_ph()` — REV Pneumatic Hub (`REV-11-1852`, 111.1 × 47.6 × 19.1 mm, 74 g)
- `frc_ctre_pcm()` — CTRE Pneumatics Control Module (`CTR-14-806777`, 69.1 × 56.9 × 19.7 mm, 62 g)
- `frc_air_compressor()` — VIAIR 90C 12 V compressor (`am-2005`, 150.0 × 53.3 × 114.3 mm, 1,089 g)
- `frc_air_tank()` — Clippard 574 mL plastic air reservoir (`am-2649`, 63.5 mm OD × 311.2 mm, 290 g)
- `frc_pneumatic_cylinder(bore_mm = 20.0, stroke_mm = 100.0, extension = 0.0, rod_d_mm = 8.0)` — double-acting cylinder (`extension` from `0.0` retracted to `1.0` extended)
- `frc_pancake_cylinder(extension = 0.0)` — compact `3/4" × 1/2"` Fabco/VEXpro pancake cylinder (`217-2778`, 78 g)

### `banner.scad` — *FIRST* Blue Banner
- Constant: `FRC_BANNER_BLUE` (`[0.059, 0.294, 0.796, 1.0]`, `#0f4bcb`).
- `frc_blue_banner(width = 620, cable_height = 600, ...)` — standalone Blue Banner in the XZ plane with its swallowtail notch and 4-color *FIRST* icon.

### `rebels.scad` — Team 2702 Rebels Presets & Bumper Helper
An example team-specific wrapper showing how any FRC team can store its own part numbers, colors, and bumper geometry on top of `libraries/frc/`:
- Palette: `REBELS_RED`, `REBELS_BLACK`, `REBELS_WHITE`, `REBELS_ALUMINUM`, `REBELS_POLYCARBONATE`.
- Presets: `reb_0001_bearing(...)`, `reb_0002_hex_collar_375()`, `reb_0003_hex_collar_500()`, `reb_0004_hex_clip_spacer(...)`, `reb_0005_hex_spacer(...)`, `reb_0008_htd5m_pulley(...)`, `reb_0009_gt2_pulley(...)`, `reb_0010_gear_20dp(...)`, `reb_0011_round_spacer_10(...)`, `reb_0012_round_spacer_250(...)`, `reb_0014_sprocket_25(...)`, `reb_0015_sprocket_35(...)`, `reb_0016_heat_insert(...)`, `reb_0018_bearing_retainer(cantilevered = false)`, `reb_0020_round_clip_spacer_375(...)`.
- Bumper envelope: `frc_bumper_segment(length = 762, alliance = "red", name = "Bumper Segment")`.
