# GitHub Copilot Instructions — OpenSCAD FRC

Follow **[AGENTS.md](../AGENTS.md)** as the canonical rule set for this repository.

## FRC CAD & OpenSCAD
- Prefer `openscad_frc_mcp` MCP tools over repeated `openscad` CLI invocations.
- Keep OpenSCAD dimensions in **mm** (`frc_in(...)` / `frc_ft(...)` for inches/feet) and reuse `include <frc/all.scad>` COTS parts & hole patterns (`motors`, `gearboxes`, `swerve`, `motion`, `electronics`, `pneumatics`, `tubing`, `fasteners`).
- Wrap physical solids in `part("name", material=..., process=..., thickness=..., infill=..., mass_g=..., vendor=...)`.
- Validate parts with `inspect_geometry` (`is_manifold == true`, `degenerate_triangles == 0`, `grounded == true` for 3D prints).
- Audit assemblies with `check_interference`, `check_frame_perimeter`, and `generate_bom`.
- Export `process="cnc"` plates with `export_cnc_plates` (layered DXF + SVG + corner relief), never manual `projection()`.
- Visually check `render_views` (`preview` / `studio`) or `render_cinema` (Blender Cycles) PNGs before finalizing.

## Codebase Contributions
- C++ must conform to `.clang-format` (`./scripts/beautify.sh --check`).
- Guard `part()` tests behind `Feature::ExperimentalPart.is_enabled()` so `Linux Release Tests` stays green.
- Preserve loopback-only binding, Host/Origin validation, and reserved-port blocks (`18789`, `18790`, `11434`) in `GuiMcpServer`, and Bearer-token / loopback checks in `openscad_mcp_launcher.py --http`.
- Keep `antigravity-plugin/openscad-frc/server/*.py` Python stdlib-only with no hardcoded user paths, and preserve user `server/external_cad_bridge.py`.
- Never commit secrets, personal paths, or private assets, and never push to upstream `openscad/openscad` unprompted.
