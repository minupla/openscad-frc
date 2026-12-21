# OpenSCAD FRC User Guide

This guide explains the *FIRST* (*For Inspiration and Recognition of Science and Technology*) Robotics Competition (FRC) features built into OpenSCAD FRC, including modeling, manufacturing checks, photorealistic rendering, and Artificial Intelligence (AI) assistant tools.

If you encounter an unfamiliar abbreviation or shop term, check the [Glossary](#7-glossary-of-robotics-cad-fabrication--ai-terms) at the bottom of this page.

---

## 1. The `part()` Module, Bill of Materials (BOM), Mass & Center of Gravity (CoG)

Every FRC robot has to stay under the game manual's weight limit and keep its **Center of Gravity (CoG)** — its balance point — as low as possible so it does not tip during fast swerve turns or endgame climbs.

Wrap your physical parts and **Commercial Off-The-Shelf (COTS)** hardware (items you buy rather than make) in `part(...)` to attach material, manufacturing, and weight data without changing the solid Three-Dimensional (3D) shape:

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

### Supported `part()` Parameters

| Parameter | Purpose |
| --- | --- |
| `name` | Display name used in BOM tables, file exports, and viewer highlighting |
| `material` | Built-in density preset name or a custom `.sldmat` material name |
| `density` | Manual density override in grams per cubic centimeter (`g/cm³`) |
| `process` | Manufacturing method: `"cnc"` (Computer Numerical Control router/mill/laser/waterjet), `"3dp"` (3D printed), `"cots"` (purchased), etc. Only `"cnc"` parts export as flat Drawing Exchange Format (DXF) plates. |
| `thickness` | Nominal stock thickness in millimeters (mm) for CNC plates |
| `infill` | 3D print interior fill percentage (`25` or `0.25` for 25% infill) |
| `mass_g` / `mass_lb` | Manual weight per part in grams or pounds (ideal for COTS motors and gearboxes whose real weight includes magnets and copper wire) |
| `part_number`, `vendor` | Ordering metadata shown in the BOM |
| `color`, `alpha` | Optional color and transparency hint (`alpha` from `0` invisible to `1` solid) |
| `exclude_from_bom` | Skip decorative graphics or keep-out zones in BOM totals |
| `exclude_from_collision` | Skip reference geometry or keep-out zones during overlap checks |

> Outer wrapper assemblies (such as `part("intake") { part(...); ... }`) group sub-parts neatly without counting their weight twice in the BOM.

### Built-In Materials & Custom `.sldmat` Libraries

OpenSCAD FRC includes densities for common FRC materials:
- **Aluminum alloys:** `6061-Al` (standard plates and box tubing), `7075-Al` (extra-strong), `5052-Al` (sheet metal that bends cleanly), `6063-Al`, and `4032-Al`.
- **Plastics & sheets:** `polycarbonate` / `lexan` (shatter-resistant clear guards), `acrylic` (rigid clear sheet), `delrin` (low-friction machinable plastic), `hdpe` (High-Density Polyethylene), `uhmw` (Ultra-High-Molecular-Weight polyethylene — very slippery for chutes and bumpers), `coroplast` (corrugated plastic sheet), and `pc-blend` (polycarbonate blend).
- **3D-printing filaments:** `pla` (Polylactic Acid — easy to print for prototypes), `petg` (Polyethylene Terephthalate Glycol — tougher and less brittle than PLA), `pa-cf` (Polyamide / Nylon reinforced with Carbon Fiber — very strong for gears and mounts), and `% FILL` presets.
- **Other materials:** `plastic`, `carbon-fiber`, `steel`, `stainless`, `wood`, `foam`.

Pass `sldmat_file` to the **Model Context Protocol (MCP)** `generate_bom` tool to read custom Extensible Markup Language (XML) `.sldmat` material databases (both UTF-8 and UTF-16 encodings) exported from other Computer-Aided Design (CAD) suites.

---

## 2. Engineering Audits & CNC Plate Export

Run these automated checks through the headless MCP server (`openscad --mcp`) or through a connected AI assistant:

- **`generate_bom`**: Groups identical parts, lists quantities, unit and total weight (grams and pounds), world-space CoG, and pass/fail status against your weight limit. Can save Comma-Separated Values (CSV) and Markdown tables.
- **`check_interference`**: Checks whether two solid parts accidentally pass through each other. First it runs a fast **Axis-Aligned Bounding Box (AABB)** check (comparing simple imaginary boxes around each part), then it computes the exact 3D overlap volume using Manifold. Touching faces are allowed, and `%` background or `exclude_from_collision=true` parts are skipped. Set `clearance_mm` to flag parts that sit too close together.
- **`check_frame_perimeter`**: Verifies your robot's frame perimeter size, maximum extension envelope during a match, height limit, and carpet ground contact.
- **`export_parts`**: Exports all named `part()` solids in one pass, using either `"local"` (part-centered) or `"world"` (assembled robot) coordinates.
- **`export_cnc_plates`**: Prepares flat `process="cnc"` plates for your team's CNC router, laser cutter, or waterjet. It detects each plate's orientation automatically (even vertical, tilted, or upside-down plates), groups identical plates to track quantities, and exports layered DXF files plus optional Scalable Vector Graphics (SVG) previews:
  - `OUTLINE` — the outer cut path of the plate
  - `THROUGH_HOLES` — holes and cutouts that go all the way through
  - `POCKET_<depth>` — partial-depth recessed areas milled from the front face
  - `BACK_POCKET_<depth>` — partial-depth recessed areas milled from the back face
  - **Tool compensation & corner reliefs:** Set `tool_diameter_in` and `corner_relief` to adjust for cutting-tool width (*kerf*) and add selective **dogbone** or **T-bone** corner reliefs. Because a spinning router bit is round, it cannot cut a perfectly sharp inside 90° corner — these small circular notches clear room so square tubing or interlocking tabs seat flat.

---

## 3. STEP (`.step`/`.stp`) I/O & Manifold Repair

Most robotics vendors (REV, West Coast Products, AndyMark, McMaster-Carr) publish exact CAD models in **Standard for the Exchange of Product Data (STEP)** format (`.step` or `.stp`). STEP files store smooth mathematical surfaces — known as **Boundary Representation (B-Rep)** — instead of flat triangles.

When OpenSCAD FRC is built with **Open CASCADE Technology (OCCT)** (`-DENABLE_OCCT=ON` or `AUTO`):

- **Import**: Call `import("part.step");` to bring in STEP assemblies with per-face Red-Green-Blue-Alpha (RGBA) color and transparency, automatic unit conversion to millimeters, and `id=` or `layer=` filtering.
- **Export**: Save `.step` or `.stp` files as clean AP214 STEP geometry with coplanar faces merged (`ShapeUpgrade_UnifySameDomain`).
- **Manifold Multi-Shell Repair**: A *manifold* (watertight) mesh has no leaks, gaps, or flipped triangles — required for reliable 3D printing and Boolean math. If an imported mesh is not watertight yet, OpenSCAD FRC runs a 4-stage automatic repair pipeline:
  1. **Spatial 3×3×3 vertex welding** to snap nearly identical corner points together across cell boundaries.
  2. **Connected-component separation, Breadth-First Search (BFS) face orientation, and seam stitching** so every triangle faces outward and neighboring shells join cleanly.
  3. **Planar boundary-loop ear-clipping** to patch tiny flat leaks while refusing to plug real open bores or tunnels.
  4. **Adaptive fine/coarse tolerance selection** while ignoring disconnected 2D decal sheets.

---

## 4. Studio & Blender Cycles Cinema Renders

Use the fast **StudioRenderer** for everyday design reviews, and switch to **Blender Cycles** when you want photorealistic lighting for reveal videos, sponsor presentations, or awards binders.

### Graphics Processing Unit (GPU) StudioRenderer v2 (Built-In & Fast)
- **Graphical User Interface (GUI)**: **File → Export → Export Promo Studio Render...**
- **Command-Line Interface (CLI)**: `openscad --studio --studio-backdrop=studio_dark -o hero.png robot.scad`
- **MCP**: `render_views` with `mode: "studio"`
- Backdrops: `studio_dark`, `studio_light`, `studio_crimson` (`rebels_red`), `transparent`.
- Uses AgX-inspired tone mapping, two-pass Fresnel shading for realistic clear polycarbonate, 3-point studio lighting, soft floor contact shadows, optional floor reflections, and 2× **Supersampling Anti-Aliasing (SSAA)** (rendering larger internally and downscaling for crisp, smooth edges).

### Blender Cycles Cinema Renderer (Photorealistic Path-Tracing)
Requires an optional local install of Blender 4.x/5.x (set `BLENDER_EXE` or let OpenSCAD FRC find it in standard install folders or on `PATH`) and Python 3.10+.

- **GUI**: **File → Export → Export Cinema Render (Blender Cycles)...** (uses your current viewport camera, remembers your Blender path, and runs in the background with a Cancel button).
- **MCP**: `render_cinema` (runs headless Blender Cycles with NVIDIA RTX OptiX GPU acceleration when available).
- Key options:
  - `backdrop`: `cinema_dark`, `cinema_light`, or `transparent` (with optional `crop_alpha` to trim empty borders).
  - `floor_style`: `studio_concrete`, `frc_carpet`, or `seamless`.
  - `hdri_name`, `hdri_rotation_deg`, `hdri_strength`: **High Dynamic Range Image (HDRI)** environment lighting — a 360° light map stored in OpenEXR (`.exr`) or `.hdr` format that gives metal parts realistic reflections. Supports built-in Blender EXR names or absolute file paths.
  - `decals`: flat laminated vinyl or printed stickers placed on robot panels (`image`, `name`, `origin`, `u_axis`, `v_axis`, `width_mm`, `height_mm`, `roughness`, `coat_weight`, `double_sided`).
  - `fstop` & `focus_point`: optional portrait **Depth of Field (DoF)** to softly blur the background around `[fx, fy, fz]` (in mm).
  - `postprocess`: compositor lens glare and color grading.
- Automatically applies physically based materials for clear Lexan (**Index of Refraction (IOR)** `1.586` with light absorption), brushed 6061-T6 aluminum, anodized aluminum, crevice **Ambient Occlusion (AO)** (subtle dark shading in tight corners), natural surface roughness variation, 1000D Cordura bumper fabric weave, and satin nylon banner fabric.

---

## 5. Connecting AI Assistants (MCP)

**Model Context Protocol (MCP)** lets AI assistants safely talk to OpenSCAD FRC to inspect models, check interferences, export CNC plates, and take renders — instead of guessing from code alone.

Open **Window → Connect AI Assistants (MCP Setup)...** in the desktop GUI to inspect detected tools, toggle the local server, and install or copy ready-made configurations:

| Client | Connection Method | Setup |
| --- | --- | --- |
| **Antigravity** | `stdio` + MCP App User Interface (UI) (`ui://openscad-frc/viewer.html`) | One-click **Install / Sync Antigravity Plugin** to `~/.gemini/config/plugins/openscad-frc` (keeps any custom `server/external_cad_bridge.py`). |
| **Claude Desktop** | `stdio` | One-click update to `claude_desktop_config.json` (creates a `.bak` backup and preserves your other servers). |
| **Claude Code CLI** | `stdio` | Copy-paste the `claude mcp add openscad-frc ...` command. |
| **ChatGPT Desktop / Codex CLI** | `stdio` | One-click update to `~/.codex/config.toml` (Tom's Obvious, Minimal Language (TOML) config with `.bak` backup) or copy `codex mcp add`. |
| **ChatGPT Web (Developer Mode)** | Streamable Hypertext Transfer Protocol (HTTP) | Run `python openscad_mcp_launcher.py --http --port 27184 --http-token <token>` and share it securely over **Hypertext Transfer Protocol Secure (HTTPS)** using `cloudflared tunnel --url http://127.0.0.1:27184`. |
| **Cursor / VS Code / Windsurf / Cline** | `stdio` | Copy the standard JavaScript Object Notation (JSON) `mcpServers` snippet. |

> **What does `stdio` mean?** Standard input/output (`stdio`) is a private text pipe directly between your AI app and OpenSCAD FRC on the same computer — no internet ports are opened.

### Server Modes
- **Full MCP Suite (Python Launcher)**: Runs `antigravity-plugin/openscad-frc/server/openscad_mcp_launcher.py` (standard-library Python only) to wrap `openscad --mcp` with the 3D Viewer side panel, Cycles Cinema renderer, and Live GUI bridge.
- **Native Binary Only**: Runs `openscad --mcp` directly with no Python required.

### AI Assistant Rules & `initialize.instructions`
- Repository rule files guide all major AI assistants: `AGENTS.md` (shared rules), `CLAUDE.md`, `.github/copilot-instructions.md`, `.cursor/rules/openscad-frc.mdc`, and `antigravity-plugin/openscad-frc/rules/AGENTS.md`.
- Each MCP server (`openscad --mcp`, `GuiMcpServer`, and `openscad_mcp_launcher.py`) also sends short workflow rules inside `initialize.result.instructions` during startup so connected bots automatically reuse `libraries/frc/`, wrap parts in `part()`, verify printability and collisions, and inspect renders.

### Security Model
- The desktop GUI MCP server (**Window → Enable Live MCP Server (`127.0.0.1:27183`)** or `--gui-mcp-port=<port>`) listens **only on `127.0.0.1`** (the *loopback* address — your own computer only, unreachable from other devices on shop Wi-Fi). It checks `Host` and `Origin` headers to block **Domain Name System (DNS)** rebinding and cross-site browser attacks, and refuses reserved local ports (`18789`, `18790`, `11434`).
- `openscad_mcp_launcher.py --http` checks a secret **Bearer token** (like a temporary password sent in the request header) using constant-time comparison whenever `--http-token` is set. Always use a token when tunneling over HTTPS. Without a token, it only accepts loopback connections.

---

## 6. CLI Reference

| Flag | Description |
| --- | --- |
| `--mcp` | Run the persistent **JSON Remote Procedure Call (JSON-RPC) 2.0** MCP server over `stdio`. Keeps **File Descriptor 1 (FD 1 / `stdout`)** strictly clean for protocol messages, separate from log output. |
| `--gui-mcp-port=<port>` | Start the desktop GUI loopback HTTP MCP server automatically on launch (default port `27183`). |
| `--params-json=<json\|@file>` | Safely pass JSON variable values (strings, arrays, booleans, numbers) without shell quoting issues. |
| `--studio` | Render an image using GPU `StudioRenderer` v2. |
| `--studio-backdrop=<preset>` | Choose `studio_dark`, `studio_light`, `studio_crimson` (`rebels_red`), or `transparent`. |
| `--enable=part` | Enable the native `part()` metadata module (turned on automatically with `--mcp`). |
| `--enable=lazy-union` | Keep sibling parts as separate solids instead of fusing them into one shape, preserving individual colors in `.3mf` and Cinema renders. |

---

## 7. Glossary of Robotics, CAD, Fabrication & AI Terms

| Term / Acronym | Definition |
| --- | --- |
| **3DP** | Three-Dimensional Printing (also called additive manufacturing) — building a part layer by layer from plastic filament or resin. |
| **AABB** | Axis-Aligned Bounding Box — an imaginary box lined up with X, Y, and Z around a part, used for super-fast rough collision checks before exact math. |
| **AI** | Artificial Intelligence — software assistants that can read code, inspect geometry, and call OpenSCAD FRC tools to help design and verify parts. |
| **AO** | Ambient Occlusion — subtle realistic darkening inside tight corners and crevices where ambient light has a harder time reaching. |
| **B-Rep** | Boundary Representation — how CAD files like STEP describe exact smooth curves and flat planes mathematically, rather than approximating them with triangles. |
| **Bearer Token** | A secret random string sent in an HTTP header to prove a client (such as ChatGPT Web) is allowed to access your tunneled MCP server. |
| **BFS** | Breadth-First Search — a step-by-step graph walk used during mesh repair to make sure neighboring triangles face outward consistently. |
| **BOM** | Bill of Materials — a structured list of every part on a robot, including quantity, material, vendor, and mass. |
| **CAD** | Computer-Aided Design — software for creating accurate 2D drawings and 3D models before building physical parts. |
| **CLI** | Command-Line Interface — typing text commands in a terminal instead of clicking menus in a GUI. |
| **CNC** | Computer Numerical Control — computer-guided shop machines (routers, mills, laser cutters, waterjets) that cut shapes directly from digital files. |
| **CoG** | Center of Gravity — the exact point where a robot's total weight balances in 3D space. A lower CoG makes a robot more stable. |
| **COTS** | Commercial Off-The-Shelf — pre-made hardware (motors, bearings, bolts, pulleys) purchased from robotics or industrial suppliers. |
| **CSV** | Comma-Separated Values — a plain-text spreadsheet format you can open in Excel or Google Sheets. |
| **DNS** | Domain Name System — the internet directory that translates readable hostnames into numeric IP addresses. |
| **DoF** | Depth of Field — a camera lens effect where your main subject is sharply in focus and the foreground or background is softly blurred. |
| **Dogbone / T-Bone Relief** | A tiny rounded notch cut into an inside 90° CNC corner so a square part (like box tubing or a tab) fits flush despite the round shape of a spinning router bit. |
| **DXF** | Drawing Exchange Format — a standard 2D vector drawing format used by CNC routers, laser cutters, and waterjets. |
| **EXR / HDRI** | OpenEXR (`.exr`) / High Dynamic Range Image — a wide-brightness-range 360° image used in 3D rendering to cast natural lighting and reflections. |
| **FD 1 (`stdout`)** | File Descriptor 1 — a program's standard output stream. Keeping logs out of FD 1 prevents corrupting MCP JSON messages. |
| **FHCS** | Flat Head Cap Screw — tapered countersunk screw that sits flush with a plate surface. |
| **FRC** | *FIRST* (*For Inspiration and Recognition of Science and Technology*) Robotics Competition — a high school robotics competition where teams design, build, and program 120+ lb robots each season. |
| **Fresnel Effect** | Real-world optical behavior where clear materials like glass or polycarbonate look see-through head-on but more reflective at shallow grazing angles. |
| **GPU** | Graphics Processing Unit — hardware specialized for fast parallel math, used for 3D previews and ray-traced renders. |
| **GT2** | Gates Tooth 2 — a rounded timing-belt tooth profile (3 mm pitch is common on compact FRC intakes and arms). |
| **GUI** | Graphical User Interface — the visual app window with buttons, menus, and a 3D viewport. |
| **HDPE / UHMW** | High-Density Polyethylene / Ultra-High-Molecular-Weight polyethylene — tough, low-friction plastics commonly used for intake rails, guides, chain tensioners, and wear pads. |
| **HTTP / HTTPS** | Hypertext Transfer Protocol (Secure) — the web protocol used for remote APIs and connectors. HTTPS encrypts traffic so passwords and tokens stay private. |
| **Infill** | The percentage and pattern of plastic printed inside a 3D-printed part (`0%` hollow to `100%` solid). |
| **IOR** | Index of Refraction — a number describing how strongly a transparent material bends light (clear polycarbonate / Lexan is `1.586`). |
| **JSON / JSON-RPC** | JavaScript Object Notation / Remote Procedure Call — lightweight structured text used to send MCP commands and results between apps. |
| **Kerf** | The width of material vaporized or removed by a laser beam, waterjet stream, or spinning cutting bit. |
| **Loopback (`127.0.0.1`)** | A private network address that always points back to the same computer you are using — other laptops on the shop network cannot reach it. |
| **Manifold (Watertight)** | A closed 3D mesh with no leaks, overlapping shells, or inverted triangles. Required for accurate 3D slicing and collision math. |
| **MCP** | Model Context Protocol — an open standard letting AI assistants connect safely to local apps and engineering tools. |
| **OCCT** | Open CASCADE Technology — the open-source CAD geometry kernel used to read and write STEP files. |
| **PA-CF / PETG / PLA** | Common 3D-printing filaments: Polyamide-Carbon Fiber (very strong), Polyethylene Terephthalate Glycol (durable), and Polylactic Acid (easy prototyping). |
| **PCM / PH** | Pneumatics Control Module (CTRE) / Pneumatic Hub (REV Robotics) — control boards that switch compressed-air solenoids and run the air compressor. |
| **PDP / PDH** | Power Distribution Panel (CTRE) / Power Distribution Hub (REV Robotics) — the main breaker board that splits battery power to motors and electronics. |
| **Pocket** | A recessed CNC cut that removes material only partway through a plate instead of cutting all the way through. |
| **Polycarbonate (Lexan)** | A very tough, shatter-resistant clear plastic favored in FRC for shields, chutes, and lightweight flex plates. |
| **PSI** | Pounds per Square Inch — unit of air pressure (FRC pneumatic systems are regulated up to 120 PSI stored and 60 PSI working). |
| **RGBA** | Red, Green, Blue, Alpha — four numbers describing a color plus its transparency (`Alpha`). |
| **RSL** | Robot Signal Light — the mandatory orange beacon that blinks when a robot is enabled and stays solid when disabled. |
| **SDS** | Swerve Drive Specialties — vendor of the MK4i and MK5n swerve drive modules. |
| **Shore A Durometer** | Scale measuring how soft or hard rubber wheels are (`30A`–`35A` squish easily for intakes; `60A`–`80A` are firmer). |
| **SPDT** | Single-Pole Double-Throw — a common three-terminal limit switch wiring layout with both Normally Open and Normally Closed contacts. |
| **SSAA** | Supersampling Anti-Aliasing — rendering an image at higher resolution (e.g., 2×) and shrinking it back down to eliminate jagged stair-step edges. |
| **STEP** | Standard for the Exchange of Product Data (`.step`/`.stp`) — the standard vendor CAD exchange format storing exact 3D surfaces and colors. |
| **SVG** | Scalable Vector Graphics — a crisp, resolution-independent 2D image format used for laser/CNC cut previews and web diagrams. |
| **ToF** | Time-of-Flight — an optical sensor that measures distance by timing how fast a tiny light pulse bounces back from a game piece. |
| **TOML** | Tom's Obvious, Minimal Language — a readable configuration file format used by tools such as Codex CLI. |
| **UI** | User Interface — the visual controls and panels a person interacts with in an app. |
| **VRM** | Voltage Regulator Module — converts variable 12 V battery power into steady 12 V and 5 V rails for radios and low-power sensors. |
| **XML** | Extensible Markup Language — a tag-based text file format used by `.sldmat` material libraries. |
