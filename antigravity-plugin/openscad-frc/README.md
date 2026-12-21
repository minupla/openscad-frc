# OpenSCAD FRC Antigravity Plugin

Antigravity MCP App bundle for **OpenSCAD FRC** (`openscad --mcp`), bringing:

- **Interactive Three.js 3D Sidecar Viewer (`open_3d_viewer`)** — orbit/pan, translucent polycarbonate PBR glass, radial explode slider, X/Y/Z live section cuts, clickable `part()` BOM table, collision highlighting, and direct chat context attachment.
- **Live OpenSCAD Desktop GUI MCP Bridge (`gui_*` tools)** — inspect and drive an open OpenSCAD GUI window (`127.0.0.1:27183/mcp` or `--gui-mcp-port`) to capture viewports, sync cameras, scrub `$t` animations, apply source edits, and highlight parts live.
- **Single-Eval Headless CAD Engine (`openscad --mcp`)** — warm AST/geometry/VBO caches, Studio promotional hero renders, STEP (`.step`/`.stp`) import/export, layered CNC plate DXFs, bundled `libraries/frc/` COTS & Blue Banner modules, and FRC BOM/mass/CoG/perimeter audits.
- **Optional External CAD Bridge** — standalone external converter bridges (placed as `server/external_cad_bridge.py`) are loaded dynamically at runtime when installed, keeping this plugin and repository focused on OpenSCAD and STEP.

## Requirements

- OpenSCAD FRC binary (`openscad` / `openscad.exe`) on `PATH`, in `~/builds/openscad-ucrt64/`, or configured via `OPENSCAD_FRC_BIN`.
- Python 3.10+ (stdlib only — no extra pip packages required).
- Optional: Blender 4.x/5.x (`BLENDER_EXE` or on `PATH`) for `render_cinema` OptiX/Cycles path-tracing.

## Connecting AI Assistants (Antigravity, Claude, ChatGPT)

From the OpenSCAD FRC desktop GUI, open **Window -> Connect AI Assistants (MCP Setup)...** for one-click plugin install, config merging, and copy-paste commands:

- **Antigravity:** Installs/syncs this plugin to `~/.gemini/config/plugins/openscad-frc` (preserving `server/external_cad_bridge.py`).
- **Claude Desktop & Claude Code:** Merges `openscad_frc_mcp` into `claude_desktop_config.json` or provides the `claude mcp add` command.
- **ChatGPT Desktop / Codex CLI:** Merges `[mcp_servers.openscad_frc]` into `~/.codex/config.toml` or provides the `codex mcp add` command.
- **ChatGPT Web (Streamable HTTP Connector):** Run `python server/openscad_mcp_launcher.py --http --port 27184 --http-token <token>` and expose it over HTTPS with `cloudflared tunnel --url http://127.0.0.1:27184`.
