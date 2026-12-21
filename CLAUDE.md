# CLAUDE.md — OpenSCAD FRC

See **[AGENTS.md](AGENTS.md)** for the full canonical rule set shared across all AI assistants.

## Quick Rules (FRC CAD & OpenSCAD)
- Prefer `openscad_frc_mcp` tools over repeated `openscad` CLI calls (`validate_scad`, `inspect_geometry`, `render_views`, `render_cinema`, `generate_bom`, `check_interference`, `check_frame_perimeter`, `export_parts`, `export_cnc_plates`, `export_model`, `inspect_cad_file`, `convert_cad_to_scad`, `gui_*`).
- Model in **mm** (`frc_in(...)` / `frc_ft(...)` for imperial specs) and reuse bundled parts via `include <frc/all.scad>` (including `motors`, `gearboxes`, `swerve`, `motion`, `electronics`, `pneumatics`, `tubing`, and `fasteners`).
- Wrap physical parts and COTS items in `part("name", material=..., process=..., thickness=..., infill=..., mass_g=..., vendor=...)`.
- Check `is_manifold`, `degenerate_triangles`, and `grounded` via `inspect_geometry` before exporting.
- Run `check_interference`, `check_frame_perimeter`, and `generate_bom` before finalizing multi-part assemblies.
- Use `export_cnc_plates` (not manual `projection()`) for `process="cnc"` DXF/SVG outputs.
- Visually inspect rendered PNGs from `render_views` (`mode="preview"` / `"studio"`) or `render_cinema` (Blender Cycles) before presenting designs.

## Quick Rules (Repository Edits)
- Format C++ to `.clang-format` (`./scripts/beautify.sh --check`).
- Guard `part()` unit tests with `Feature::ExperimentalPart.is_enabled()` for non-experimental CI.
- Keep `GuiMcpServer` loopback-only (`127.0.0.1`), keep reserved ports blocked (`18789`, `18790`, `11434`), and keep plugin Python scripts stdlib-only and portable.
- Preserve `server/external_cad_bridge.py` when syncing/installing `antigravity-plugin/openscad-frc/`.
- Never push or open PRs against upstream `openscad/openscad` unless explicitly requested.
