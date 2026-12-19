# OpenSCAD FRC Antigravity Plugin

Antigravity MCP App bundle for **OpenSCAD FRC** (`openscad --mcp`), bringing:

- **Interactive Three.js 3D Sidecar Viewer (`open_3d_viewer`)** — orbit/pan, translucent polycarbonate PBR glass, radial explode slider, X/Y/Z live section cuts, clickable `part()` BOM table, collision highlighting, and direct chat context attachment.
- **Live OpenSCAD Desktop GUI MCP Bridge (`gui_*` tools)** — inspect and drive an open OpenSCAD GUI window (`127.0.0.1:27183/mcp` or `--gui-mcp-port`) to capture viewports, sync cameras, scrub `$t` animations, apply source edits, and highlight parts live.
- **Single-Eval Headless CAD Engine (`openscad --mcp`)** — warm AST/geometry/VBO caches, Studio promotional hero renders, STEP (`.step`/`.stp`) import/export, layered CNC plate DXFs, bundled `libraries/frc/` COTS & Blue Banner modules, and FRC BOM/mass/CoG/perimeter audits.
- **Optional External CAD Bridge** — standalone external converter bridges (placed as `server/external_cad_bridge.py`) are loaded dynamically at runtime when installed, keeping this plugin and repository focused on OpenSCAD and STEP.

## Requirements

- OpenSCAD FRC binary (`openscad` / `openscad.exe`) on `PATH`, in `~/builds/openscad-ucrt64/`, or configured via `OPENSCAD_FRC_BIN`.
- Python 3.10+ (stdlib only — no extra pip packages required).
