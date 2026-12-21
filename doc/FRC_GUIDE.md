# OpenSCAD FRC User Guide

This guide covers the FRC-specific modeling, manufacturing, rendering, and AI assistant features added on top of upstream OpenSCAD.

---

## 1. The `part()` Module & BOM / Mass / CoG

Wrap physical parts and COTS hardware in `part(...)` to attach manufacturing and mass metadata without altering solid geometry:

```scad
part("intake") {
    part("side_plate", material="6061-Al", process="cnc", thickness=3.175, color="silver")
        cube([200, 50, 3.175]);

    translate([0, 0, 20])
        part("roller", material="PLA", process="3dp", infill=25, color="purple")
            cylinder(d=38.1, h=300, $fn=32);

    translate([20, 10, 0])
        part("kraken", process="cots", mass_g=568, vendor="WCP")
            cylinder(d=60, h=72, $fn=32);
}
```

### Supported `part()` Parameters

| Parameter | Purpose |
| --- | --- |
| `name` | Display name used for BOM grouping, exports, and highlighting |
| `material` | Built-in density key or custom `.sldmat` material name |
| `density` | Explicit density override (g/cm³) |
| `process` | `"cnc"`, `"3dp"`, `"cots"`, etc. (`"cnc"` selects parts for DXF export) |
| `thickness` | Nominal stock thickness in mm (for CNC plates) |
| `infill` | 3D print infill percentage (`25` or `0.25`) |
| `mass_g` / `mass_lb` | Explicit per-instance mass override (ideal for COTS assemblies) |
| `part_number`, `vendor` | BOM sourcing metadata |
| `color`, `alpha` | Optional appearance hint |
| `exclude_from_bom` | Omit decorative or envelope geometry from BOM totals |
| `exclude_from_collision` | Omit keep-out or reference geometry from interference checks |

> Outer wrapper assemblies (like `part("intake") { part(...); ... }`) group sub-parts without double-counting mass in BOM output.

### Built-In Materials & Custom `.sldmat` Libraries

Built-in densities include `6061-Al`, `7075-Al`, `5052-Al`, `6063-Al`, `4032-Al`, `polycarbonate`/`lexan`, `acrylic`, `delrin`, `hdpe`, `uhmw`, `coroplast`, `pc-blend`, `pla`, `petg`, `pa-cf`, `plastic`, `carbon-fiber`, `steel`, `stainless`, `wood`, `foam`, and `% FILL` 3D-print presets.

Pass `sldmat_file` to the MCP `generate_bom` tool to load UTF-8 or UTF-16 XML `.sldmat` material libraries (such as exported CAD material databases).

---

## 2. Engineering Audits & CNC Plate Export

Available through the headless MCP server (`openscad --mcp`) and AI assistants:

- **`generate_bom`**: Groups repeated parts, reports quantities, unit/total mass (g & lb), world-space Center of Gravity, weight-limit pass/fail, and writes optional CSV and Markdown tables.
- **`check_interference`**: Runs broad-phase AABB filtering plus exact Manifold intersection volume checks (touching faces are ignored; `%` background and `exclude_from_collision=true` parts are skipped). Also supports minimum clearance checking via `clearance_mm`.
- **`check_frame_perimeter`**: Verifies robot frame perimeter dimensions, extension envelope limits, height cap, and carpet ground contact.
- **`export_parts`**: One-pass export of named `part()` solids in `"local"` or `"world"` coordinates.
- **`export_cnc_plates`**: Automatically detects each `process="cnc"` plate's orientation (even vertical/tilted/upside-down plates), deduplicates identical plates for quantity tracking, slices through-holes and multi-depth pockets, and exports layered DXFs + optional SVG previews:
  - `OUTLINE`
  - `THROUGH_HOLES`
  - `POCKET_<depth>`
  - `BACK_POCKET_<depth>`
  - Supports kerf compensation and selective **dogbone / T-bone** corner reliefs (`tool_diameter_in`, `corner_relief`).

---

## 3. STEP (`.step`/`.stp`) I/O & Manifold Repair

When built with OpenCASCADE (`-DENABLE_OCCT=ON` or `AUTO`):

- **Import**: `import("part.step");` imports STEP assemblies with per-face RGBA colors, automatic unit scaling to millimeters, and `id=`/`layer=` filtering.
- **Export**: Export `.step`/`.stp` as coplanar-unified AP214 geometry via `ShapeUpgrade_UnifySameDomain`.
- **Manifold Multi-Shell Repair**: Imported meshes that aren't immediately watertight go through a 4-stage repair pipeline:
  1. Spatial 3×3×3 vertex welding across trim cell boundaries.
  2. Connected-component decomposition, BFS orientation, and cross-component seam stitching.
  3. Planar boundary-loop ear-clipping (while rejecting unclosed open shells/bores that would plug holes).
  4. Adaptive fine/coarse tolerance selection while ignoring disconnected 2D decal sheets.

---

## 4. Studio & Blender Cycles Cinema Renders

### GPU StudioRenderer v2 (Built-In, Fast)
- **GUI**: **File → Export → Export Promo Studio Render...**
- **CLI**: `openscad --studio --studio-backdrop=studio_dark -o hero.png robot.scad`
- **MCP**: `render_views` with `mode: "studio"`
- Backdrops: `studio_dark`, `studio_light`, `studio_crimson` (`rebels_red`), `transparent`.
- Features AgX-inspired tone mapping, two-pass Fresnel translucent polycarbonate glass, 3-point lighting, soft floor contact shadows, optional floor reflection, and 2× SSAA.

### Blender Cycles Cinema Renderer (Photorealistic Path-Tracing)
Requires an optional local install of Blender 4.x/5.x (`BLENDER_EXE` or auto-detected from standard install locations / `PATH`) and Python 3.10+.

- **GUI**: **File → Export → Export Cinema Render (Blender Cycles)...** (uses current viewport camera, saves your Blender path preference, runs asynchronously with a cancelable progress dialog).
- **MCP**: `render_cinema` (runs headless Blender Cycles via RTX OptiX GPU when available).
- Key options:
  - `backdrop`: `cinema_dark`, `cinema_light`, `transparent` (with optional `crop_alpha`)
  - `floor_style`: `studio_concrete`, `frc_carpet`, `seamless`
  - `hdri_name`, `hdri_rotation_deg`, `hdri_strength`: built-in Blender EXR name or absolute `.exr`/`.hdr` path with camera-ray separation
  - `decals`: planar laminated vinyl/printed decal quads (`image`, `name`, `origin`, `u_axis`, `v_axis`, `width_mm`, `height_mm`, `roughness`, `coat_weight`, `double_sided`)
  - `fstop` & `focus_point`: optional portrait Depth of Field (`[fx, fy, fz]` mm)
  - `postprocess`: compositor glare & color grading
- Automatically applies physically based shaders for optical Lexan (`IOR 1.586` + volume absorption), brushed 6061-T6, anodized aluminum, crevice AO, procedural roughness variation, 1000D Cordura bumper weave, and satin nylon banner fabric.

---

## 5. Connecting AI Assistants (MCP)

Open **Window → Connect AI Assistants (MCP Setup)...** in the desktop GUI to inspect detected tools, control the live loopback server, and install/copy ready-to-use configs:

| Client | Transport | Setup |
| --- | --- | --- |
| **Antigravity** | Stdio + MCP App UI (`ui://openscad-frc/viewer.html`) | One-click **Install / Sync Antigravity Plugin** to `~/.gemini/config/plugins/openscad-frc` (preserves any custom `server/external_cad_bridge.py`). |
| **Claude Desktop** | Stdio | One-click merge of `openscad_frc_mcp` into `claude_desktop_config.json` (creates `.bak` backup, preserves other servers). |
| **Claude Code CLI** | Stdio | Copy-paste `claude mcp add openscad-frc ...` command. |
| **ChatGPT Desktop / Codex CLI** | Stdio | One-click merge of `[mcp_servers.openscad_frc]` into `~/.codex/config.toml` (with `.bak` backup) or copy `codex mcp add`. |
| **ChatGPT Web (Developer Mode)** | Streamable HTTP | Run `python openscad_mcp_launcher.py --http --port 27184 --http-token <token>` and expose over HTTPS with `cloudflared tunnel --url http://127.0.0.1:27184`. |
| **Cursor / VS Code / Windsurf / Cline** | Stdio | Copy standard `mcpServers` JSON snippet. |

### Server Modes
- **Full MCP Suite (Python Launcher)**: Runs `antigravity-plugin/openscad-frc/server/openscad_mcp_launcher.py` (stdlib-only Python) wrapping `openscad --mcp` plus the 3D Viewer sidecar, Cycles Cinema renderer, and Live GUI bridge.
- **Native Binary Only**: Runs `openscad --mcp` directly with zero Python dependency.

### AI Assistant Rules & `initialize.instructions`
- Repository-level rule files are included for all major assistants: `AGENTS.md` (canonical cross-agent rules), `CLAUDE.md`, `.github/copilot-instructions.md`, `.cursor/rules/openscad-frc.mdc`, and `antigravity-plugin/openscad-frc/rules/AGENTS.md`.
- Every MCP server (`openscad --mcp`, `GuiMcpServer`, and `openscad_mcp_launcher.py`) also returns concise CAD workflow rules in `initialize.result.instructions` so connected bots automatically follow FRC conventions (`libraries/frc/`, `part()`, `inspect_geometry`, `check_interference`, `check_frame_perimeter`, `generate_bom`, `export_cnc_plates`, and visual render inspection).

### Security Model
- The desktop GUI MCP server (`Window → Enable Live MCP Server (127.0.0.1:27183)` or `--gui-mcp-port=<port>`) binds **exclusively to `127.0.0.1`**, validates `Host` and `Origin` headers to prevent DNS rebinding and cross-origin browser attacks, and refuses reserved local ports (`18789`, `18790`, `11434`).
- `openscad_mcp_launcher.py --http` enforces constant-time **Bearer token** auth when `--http-token` is provided (recommended whenever tunneling over HTTPS), or strict loopback `Host`/`Origin` enforcement when no token is set.

---

## 6. CLI Reference

| Flag | Description |
| --- | --- |
| `--mcp` | Run persistent JSON-RPC 2.0 MCP stdio server (FD-1 isolated from logs) |
| `--gui-mcp-port=<port>` | Start the desktop GUI loopback HTTP MCP server on launch (default `27183`) |
| `--params-json=<json\|@file>` | Quote-safe JSON variable injection (strings, arrays, booleans, numbers) |
| `--studio` | Render using GPU `StudioRenderer` v2 |
| `--studio-backdrop=<preset>` | `studio_dark`, `studio_light`, `studio_crimson` (`rebels_red`), or `transparent` |
| `--enable=part` | Enable native `part()` metadata module (auto-enabled in `--mcp` mode) |
| `--enable=lazy-union` | Keep sibling parts separate for colored `.3mf` and Cinema renders |
