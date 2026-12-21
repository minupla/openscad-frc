---
name: openscad-frc
description: >-
  OpenSCAD FRC MCP App tools (`openscad_frc_mcp`) for interactive Three.js 3D
  sidecar viewing, live OpenSCAD GUI control, persistent warm-cached geometry
  inspection, STEP CAD interop, multi-angle PNG and Studio hero rendering,
  section cuts, quote-safe JSON parameters, FRC BOM/mass/CoG reporting,
  interference checks, frame-perimeter verification, CNC/laser/waterjet 2D
  plate DXF export, and one-pass named part exports.
---

# OpenSCAD FRC & Antigravity CAD Workflow

## Overview

Use the `openscad_frc_mcp` MCP App server (multiplexing `openscad --mcp`, the
Three.js 3D viewer resource `ui://openscad-frc/viewer.html`, and the live
desktop GUI loopback HTTP bridge on `127.0.0.1:27183/mcp`) for all OpenSCAD
`.scad` inspection, interactive viewing, rendering, validation, FRC engineering
checks, and export tasks.

## Interactive 3D Sidecar Viewer (`open_3d_viewer`)

- Launch in the Antigravity side pane (`aux_pane`) or full-page (`global`)
  entrypoint, or call `open_3d_viewer` with `file`, `source`, or `{}`.
- Streams binary glTF 2.0 (`.glb`) chunks over app-only tool
  `_app_fetch_scene_chunk` to stay under the 1 MiB MCP result cap.
- Supports OrbitControls, camera presets (`Iso`, `Front`, `Right`, `Top`, `Fit`,
  `Persp/Ortho`), radial **Explode** slider, **X/Y/Z Section Cuts**, translucent
  **Polycarbonate Glass** opacity slider, crease edges, red collision highlight,
  clickable **BOM Parts** drawer, **Attach to Chat** context, and **Live GUI**
  camera/highlight sync.

## Live OpenSCAD Desktop GUI Bridge (`gui_*`)

Enable via **Window -> Enable Live MCP Server (127.0.0.1:27183)** or launch
OpenSCAD with `--gui-mcp-port=27183` (discovery written to
`<temp>/openscad-gui-mcp.json`).

- `gui_get_session` — active file, errors/warnings, camera, `$t`.
- `gui_capture_viewport` — live framebuffer PNG (base64 and/or saved file).
- `gui_set_camera` — update `vpt`, `vpr`, `vpd`, `vpf`, `projection`, `viewall`.
- `gui_set_animation_time` — scrub `$t` (`0..1`) via warm `LeafVBOCache`.
- `gui_apply_source` — open a file or replace the active editor buffer and preview.
- `gui_highlight_part` — highlight `part("<name>")` with temporary `#` marker (or `clear=true`).

## First-Class `part()` Module

Wrap physical parts and COTS components in `part(...)` so BOM, mass, CoG,
collision checking, and multi-part export work automatically:

```scad
part("intake") {
    part("side_plate", material="6061-Al", process="cnc", thickness=3.175, color="silver")
        color("silver") cube([200, 70, 3.175]);

    translate([150, 35, 3.175])
        part("roller", material="PLA", process="3dp", infill=25, color="purple")
            color("mediumpurple") cylinder(d=38.1, h=250, $fn=32);

    translate([45, 35, -72])
        part("kraken", process="cots", mass_g=568, vendor="WCP")
            color([0.16, 0.16, 0.18]) cylinder(d=60, h=72, $fn=32);
}
```

- Built-in materials include `6061-Al`, `7075-Al`, `5052-Al`, `6063-Al`,
  `4032-Al`, `polycarbonate`/`lexan`, `acrylic`, `delrin`, `hdpe`, `uhmw`,
  `coroplast`, `pc-blend`, `pla`, `petg`, `pa-cf`, `plastic`, `carbon-fiber`,
  `steel`, `stainless`, `wood`, `foam`, and `% FILL` 3D-print presets.
- Custom XML `.sldmat` material density libraries (UTF-8 or UTF-16) can be
  loaded via `sldmat_file` in `generate_bom`.

## Core Headless Tools

1. **`inspect_geometry`** — exact `bbox` (mm/in), `z_min`, `grounded`, `is_manifold`, `volume_mm3`, `surface_area_mm2`, `center_of_gravity`, diagnostics.
2. **`render_views`** — multi-view PNG renders, live 3D section cuts, and `mode: "studio"` hero renders (Fresnel glass polycarbonate, contact shadow, SSAA).
3. **`export_model`** — single or batch `variants` export (`binstl`, `step`/`stp`, `3mf`, `obj`, `off`, `dxf`, `svg`, `pdf`, `asciistl`).
4. **`list_parameters`** — extracts Customizer parameters as JSON.
5. **`validate_scad`** — fast parse + instantiation check with `line`/`column` diagnostics.
6. **`clear_cache`** — clears cached AST, geometry, and extracted parts.
7. **`generate_bom`** — grouped BOM with quantities, mass (g/lb), world CoG, CSV/Markdown tables.
8. **`check_interference`** — broad-phase AABB + exact Manifold intersection volume and clearance checks.
9. **`check_frame_perimeter`** — FRC frame perimeter, extension envelope, height cap, and carpet ground checks.
10. **`export_parts`** — one-pass named `part()` export (`space: "local"|"world"`).
11. **`export_cnc_plates`** — auto-oriented layered DXFs (`OUTLINE`, `THROUGH_HOLES`, `POCKET_<depth>`, `BACK_POCKET_<depth>`), kerf compensation, corner reliefs, and SVG previews.
12. **`inspect_cad_file`** — inspects `.step`/`.stp` (and optional external CAD formats when a bridge module is installed).
13. **`convert_cad_to_scad`** — creates `.scad` wrappers for `.step`/`.stp` (and delegates external CAD formats to `server/external_cad_bridge.py` when installed).
14. **`render_cinema`** — path-traces photorealistic cinema renders via headless Blender Cycles (RTX OptiX GPU) with true `IOR 1.586` Lexan refraction + `Volume Absorption`, crevice AO, procedural roughness variation, HDRI camera-ray separation (`hdri_name`, `hdri_rotation_deg`, `hdri_strength`), floor presets (`floor_style`: `studio_concrete|frc_carpet|seamless`), laminated planar vinyl `decals` (`{image, name, origin, u_axis, v_axis, width_mm, height_mm, roughness, coat_weight, double_sided}`), portrait DoF `focus_point` (`[fx, fy, fz]` mm), compositor `postprocess`, 1000D Cordura bumper weave, satin nylon banner fabric, and AgX tone mapping.

## Bundled FRC COTS Library (`libraries/frc/`)

Use `include <frc/all.scad>` (or `<frc/units.scad>`, `<frc/patterns.scad>`,
`<frc/tubing.scad>`, `<frc/motors.scad>`, `<frc/gearboxes.scad>`,
`<frc/swerve.scad>`, `<frc/motion.scad>`, `<frc/fasteners.scad>`,
`<frc/electronics.scad>`, `<frc/pneumatics.scad>`, `<frc/rebels.scad>`,
`<frc/banner.scad>`) for parametric box tubing, gussets, motors, planetary
gearboxes, swerve modules, bearings, shafts, collars, belts, `#25`/`#35` chains,
electronics/sensors, pneumatics, Team 2702 Rebels presets, and Blue Banner
award graphics.
