# OpenSCAD FRC Plugin Rules

When working on `.scad` files (or STEP `.step`/`.stp` and optional external CAD interop) in a workspace where `openscad_frc_mcp` tools are available:

- Prefer `openscad_frc_mcp` (`inspect_geometry`, `inspect_cad_file`, `convert_cad_to_scad`, `open_3d_viewer`, `render_views`, `export_model`, `export_parts`, `export_cnc_plates`, `generate_bom`, `check_interference`, `check_frame_perimeter`, `validate_scad`, `list_parameters`, and `gui_*` live GUI bridge tools) over spawning repeated `openscad` CLI subprocesses so geometry is evaluated once per edit and parameter overrides avoid shell quoting bugs.
- For interactive 3D inspection in Antigravity, call `open_3d_viewer` (renders `ui://openscad-frc/viewer.html` in the side pane with explode, section cuts, translucent polycarbonate glass, clickable BOM, and live GUI sync).
- For CNC/laser/waterjet 2D fabrication (`process="cnc"`, gussets, plates), use `export_cnc_plates` (with `export_svg=true` and `tool_diameter_in` / `corner_relief` as needed) to generate layered DXFs instead of manually writing `projection()`.
- Always check `is_manifold`, `degenerate_triangles`, and `grounded` (for standalone 3D-printable parts) via `inspect_geometry` before declaring a part export-ready.
- For multi-part FRC mechanisms using `part(...)`, run `check_interference`, `check_frame_perimeter`, and `generate_bom` before finalizing an assembly.
- Use `include <frc/all.scad>` (or focused modules such as `<frc/tubing.scad>`, `<frc/motors.scad>`, `<frc/motion.scad>`, `<frc/fasteners.scad>`, `<frc/electronics.scad>`, `<frc/patterns.scad>`, `<frc/rebels.scad>`, `<frc/banner.scad>`) for parametric COTS FRC parts compatible with stock OpenSCAD.
- Inspect rendered PNGs from `render_views` (using `mode="preview"` for F5 QA, `mode="studio"` for promotional hero renders with `glass_opacity` / clear glass polycarbonate shading, or `params: {"$t": ...}` for warm GPU-cached animation frames; omit `views` when passing a custom `camera` object) with `read_file` before presenting `.scad` files in the GUI.
