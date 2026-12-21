# OpenSCAD FRC Antigravity Plugin

**Model Context Protocol (MCP)** app bundle for **OpenSCAD FRC** (`openscad --mcp`), bringing interactive *FIRST* (*For Inspiration and Recognition of Science and Technology*) Robotics Competition (FRC) Computer-Aided Design (CAD) tools into Antigravity and other AI assistants:

- **Interactive Three.js 3D Side Panel Viewer (`open_3d_viewer`)** — Rotate and pan your robot model right inside the side pane. Includes realistic translucent polycarbonate using **Physically Based Rendering (PBR)**, an explode slider, live X/Y/Z cross-section cuts, a clickable `part()` **Bill of Materials (BOM)** table, collision highlighting, and direct chat attachment.
- **Live OpenSCAD Desktop Graphical User Interface (GUI) Bridge (`gui_*` tools)** — Inspect and control an open OpenSCAD GUI window (`127.0.0.1:27183/mcp` or `--gui-mcp-port`) to capture screenshots, sync camera angles, scrub `$t` animations, apply code edits, and highlight parts live.
- **Single-Eval Headless CAD Engine (`openscad --mcp`)** — Reuses warm **Abstract Syntax Tree (AST)**, geometry, and **Vertex Buffer Object (VBO)** caches so edits evaluate quickly. Supports Studio hero renders, **Standard for the Exchange of Product Data (STEP)** (`.step`/`.stp`) import/export, layered **Computer Numerical Control (CNC)** **Drawing Exchange Format (DXF)** plate exports, bundled `libraries/frc/` **Commercial Off-The-Shelf (COTS)** and Blue Banner modules, and BOM / mass / **Center of Gravity (CoG)** / frame-perimeter audits.
- **Optional External CAD Bridge** — Dynamically loads a user-supplied `server/external_cad_bridge.py` hook when installed, keeping this plugin focused on OpenSCAD and STEP files.

## Requirements

- OpenSCAD FRC executable (`openscad` or `openscad.exe`) on your system `PATH`, in `~/builds/openscad-ucrt64/`, or configured with the `OPENSCAD_FRC_BIN` environment variable.
- Python 3.10+ (standard library only — no extra `pip` packages needed).
- Optional: Blender 4.x/5.x (`BLENDER_EXE` or on `PATH`) for `render_cinema` photorealistic path-traced rendering via Cycles / NVIDIA OptiX.

## Connecting AI Assistants (Antigravity, Claude, ChatGPT)

In the OpenSCAD FRC desktop GUI, select **Window → Connect AI Assistants (MCP Setup)...** for one-click plugin install, automatic config updates, and copy-paste commands:

- **Antigravity:** Installs or updates this plugin in `~/.gemini/config/plugins/openscad-frc` (preserving any custom `server/external_cad_bridge.py`).
- **Claude Desktop & Claude Code:** Adds `openscad_frc_mcp` to `claude_desktop_config.json` (with a `.bak` backup) or gives you the `claude mcp add` **Command-Line Interface (CLI)** command.
- **ChatGPT Desktop / Codex CLI:** Adds `[mcp_servers.openscad_frc]` to `~/.codex/config.toml` (with a `.bak` backup) or gives you the `codex mcp add` command.
- **ChatGPT Web (Streamable HTTP Connector):** Run `python server/openscad_mcp_launcher.py --http --port 27184 --http-token <token>` and share it securely over **Hypertext Transfer Protocol Secure (HTTPS)** with `cloudflared tunnel --url http://127.0.0.1:27184`.
