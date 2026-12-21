# OpenSCAD FRC — AI Assistant Rules (`AGENTS.md`)

These rules apply to AI coding and CAD assistants working in this repository or designing FRC robots with **OpenSCAD FRC** (`openscad_frc_mcp`).

---

## 1. FRC CAD & OpenSCAD Design Rules

When creating, editing, auditing, or exporting `.scad` or `.step`/`.stp` designs with `openscad_frc_mcp` available:

1. **Use MCP tools instead of shell CLI loops.**
   Prefer `openscad_frc_mcp` (`validate_scad`, `inspect_geometry`, `list_parameters`, `render_views`, `render_cinema`, `open_3d_viewer`, `generate_bom`, `check_interference`, `check_frame_perimeter`, `export_parts`, `export_cnc_plates`, `export_model`, `inspect_cad_file`, `convert_cad_to_scad`, and `gui_*`) over spawning repeated `openscad` subprocesses. This reuses warm AST/geometry/VBO caches and avoids shell-quoting bugs.
2. **Use millimeters internally and reuse `libraries/frc/`.**
   Keep all OpenSCAD geometry in millimeters (use `frc_in(...)` and `frc_ft(...)` for imperial specs). Include `include <frc/all.scad>` (or focused modules such as `<frc/tubing.scad>`, `<frc/motors.scad>`, `<frc/gearboxes.scad>`, `<frc/swerve.scad>`, `<frc/motion.scad>`, `<frc/fasteners.scad>`, `<frc/electronics.scad>`, `<frc/pneumatics.scad>`, `<frc/patterns.scad>`, `<frc/banner.scad>`, `<frc/rebels.scad>`) instead of reinventing standard FRC COTS parts or hole patterns.
3. **Wrap every physical part and COTS assembly in `part(...)`.**
   Tag parts with `name`, `material`, `process` (`"cnc"`, `"3dp"`, `"cots"`), `thickness`, `infill`, `mass_g`/`mass_lb`, and `vendor` so BOM totals, mass/CoG, collision checking, and CNC DXF exports work automatically. Use `exclude_from_bom=true` / `exclude_from_collision=true` for keep-out or reference geometry.
4. **Verify printability & mesh health before exporting.**
   Always call `inspect_geometry` and confirm `is_manifold == true`, `degenerate_triangles == 0`, and (for standalone 3D-printed parts) `grounded == true` before declaring a part export-ready.
5. **Audit multi-part mechanisms before finalizing.**
   Run `check_interference` (collisions and `clearance_mm`), `check_frame_perimeter` (perimeter, extension, height, carpet grounding), and `generate_bom` (weight limit, world CoG, CSV/Markdown output).
6. **Use `export_cnc_plates` for 2D CNC / laser / waterjet fabrication.**
   For `process="cnc"` plates and gussets, call `export_cnc_plates` (with `export_svg=true`, `tool_diameter_in`, and `corner_relief` as needed) to emit layered DXFs (`OUTLINE`, `THROUGH_HOLES`, `POCKET_<depth>`, `BACK_POCKET_<depth>`) rather than manually writing `projection()`.
7. **Visually inspect renders before presenting designs.**
   Check rendered PNGs from `render_views` (`mode="preview"` for fast F5 QA, `mode="studio"` for promo hero renders with Fresnel glass, or `params: {"$t": ...}` for warm-cached animation frames; omit `views` when passing a custom `camera` object) — or `render_cinema` for Blender Cycles path-traced hero shots (`floor_style`, `hdri_name`, `decals`, `fstop`/`focus_point`, `postprocess`) — before presenting geometry.
8. **Use interactive viewers & live GUI sync when available.**
   In Antigravity, call `open_3d_viewer` for interactive 3D inspection (explode slider, X/Y/Z section cuts, translucent polycarbonate, clickable BOM). When the desktop GUI live MCP server is running (`127.0.0.1:27183/mcp`), use `gui_*` tools (`gui_get_session`, `gui_capture_viewport`, `gui_set_camera`, `gui_set_animation_time`, `gui_apply_source`, `gui_highlight_part`).

---

## 2. OpenSCAD FRC Codebase Contribution Rules

When modifying the OpenSCAD FRC application or plugin itself:

1. **Follow repository formatting.**
   Format C++ changes with `clang-format` matching `.clang-format` (`./scripts/beautify.sh --check` must pass). Keep Python scripts clean and runnable with Python 3.10+.
2. **Keep non-experimental CI green.**
   Guard unit tests that require `part()` metadata behind `Feature::ExperimentalPart.is_enabled()` (`if (!Feature::ExperimentalPart.is_enabled()) { CHECK(!Feature::ExperimentalPart.is_enabled()); return; }`) so `Linux Release Tests` and `Linux Examples Tests` (`ENABLE_EXPERIMENTAL=OFF`, Catch2 3.4.0) pass cleanly.
3. **Preserve MCP loopback & auth security invariants.**
   - `GuiMcpServer` must bind exclusively to `127.0.0.1`, enforce loopback `Host`/`Origin` checks, and refuse reserved local ports (`18789`, `18790`, `11434`).
   - `openscad_mcp_launcher.py --http` must enforce constant-time Bearer token auth when `--http-token` is set, or strict loopback `Host`/`Origin` validation when no token is provided.
4. **Keep the plugin portable & dependency-free.**
   - Keep `antigravity-plugin/openscad-frc/server/*.py` Python **stdlib-only** with zero hardcoded user paths.
   - Preserve any user-installed `server/external_cad_bridge.py` during plugin install/sync.
5. **No secrets, personal paths, or unsolicited upstream pushes.**
   - Never commit credentials, local user paths, private CAD models, or internal network details.
   - Never push to or open PRs against upstream `openscad/openscad` unless explicitly asked.
6. **Verify before committing.**
   - Run `OpenSCADUnitTests` (especially `[frc_lib],[mcp],[geometry],[gui_mcp],[mcp_config]`) after C++ edits.
   - Run `python -m py_compile` and `scripts/package-antigravity-plugin.py` after plugin edits.
   - Sync updated plugin files to `~/.gemini/config/plugins/openscad-frc` when developing locally with Antigravity.
