[![OpenSCAD FRC Builds & Releases](https://github.com/minupla/openscad-frc/actions/workflows/frc-release.yml/badge.svg?branch=master)](https://github.com/minupla/openscad-frc/actions/workflows/frc-release.yml)
[![License: GPL v2+](https://img.shields.io/badge/License-GPL%20v2%2B-blue.svg)](COPYING)

# OpenSCAD FRC

**OpenSCAD FRC** is a *FIRST* (*For Inspiration and Recognition of Science and Technology*) Robotics Competition (FRC)–focused fork of [OpenSCAD](https://www.openscad.org/). It gives students and mentors code-based, parametric Computer-Aided Design (CAD), automated shop checks, photorealistic renders, and built-in Artificial Intelligence (AI) assistant tools.

Every standard OpenSCAD script still works unchanged. OpenSCAD FRC adds the engineering tools FRC teams rely on during build season.

---

## Highlights

- **Part Tracking, Bill of Materials (BOM), Mass & Center of Gravity (CoG)** — Wrap each plate, Three-Dimensional (3D) printed part, or Commercial Off-The-Shelf (COTS) item (a ready-made part you buy from a vendor) in `part(...)`. OpenSCAD FRC reads the material, manufacturing process, thickness, infill, and vendor, then generates a grouped BOM in Markdown or Comma-Separated Values (CSV) format and calculates your robot's total weight and balance point (CoG). It also reads custom Extensible Markup Language (XML) `.sldmat` material libraries.
- **Automated FRC Engineering Audits** — Check for overlapping parts (collisions and minimum clearance) before you cut aluminum or print plastic. Verify that your design stays inside the game's frame perimeter, extension limit, height limit, and carpet ground plane.
- **Layered Computer Numerical Control (CNC), Laser & Waterjet Export** — Export flat `process="cnc"` plates directly to layered Drawing Exchange Format (DXF) files (`OUTLINE`, `THROUGH_HOLES`, `POCKET_<depth>`, and `BACK_POCKET_<depth>`) and Scalable Vector Graphics (SVG) previews. OpenSCAD FRC automatically offsets for cutting-tool width (*kerf*) and adds dogbone or T-bone corner reliefs so square tubes fit into inside 90° corners cut by a round router bit.
- **Standard for the Exchange of Product Data (STEP) Import/Export & Mesh Repair** — Optionally enable Open CASCADE Technology (OCCT) to import vendor `.step` / `.stp` CAD files with colors intact and export clean AP214 STEP files. When an imported mesh has tiny gaps or leaks, a 4-stage repair pipeline automatically seals it into a *manifold* (watertight) solid ready for slicing or Boolean math.
- **Bundled `libraries/frc/` Hardware & Hole-Pattern Library** — Skip redrawing common FRC parts. Drop in parametric box tubing, corner gussets, brushless motors, hex shafts, bearings, pulleys, gears, screws, control-system envelopes, bumper segments, and *FIRST* Blue Banner graphics with one line of code.
- **Studio & Blender Cycles Cinema Renders** — Create fast preview shots in the built-in Graphics Processing Unit (GPU) **StudioRenderer v2** (realistic clear polycarbonate glass, soft contact shadows, and 2× Supersampling Anti-Aliasing (SSAA)). For reveal videos, sponsor decks, or award binders, export path-traced hero renders using optional headless **Blender Cycles** from **File → Export → Export Cinema Render (Blender Cycles)...** or the `render_cinema` AI tool.
- **One-Click AI Assistant Connections via Model Context Protocol (MCP)** — Open **Window → Connect AI Assistants (MCP Setup)...** in the desktop Graphical User Interface (GUI) to connect AI tools to your live OpenSCAD window (`127.0.0.1:27183/mcp`, restricted to your own computer for safety). Built-in setup helpers support:
  - **Antigravity** (interactive Three.js 3D Viewer side panel and live GUI sync)
  - **Claude Desktop & Claude Code**
  - **ChatGPT Desktop / OpenAI Codex Command-Line Interface (CLI)**
  - **ChatGPT Web / Developer Mode** (token-protected Streamable Hypertext Transfer Protocol (HTTP) server with a Cloudflare Tunnel Hypertext Transfer Protocol Secure (HTTPS) guide)
  - **Cursor, VS Code, Windsurf, Cline**, and other standard input/output (`stdio`) MCP clients

---

## Quick Start

Create a new `.scad` file and include the bundled FRC library:

```scad
include <frc/all.scad>

// 15T -> 38T (#25 chain): 38:15 (~2.53:1) coprime "hunting-tooth" ratio, exact 66-link loop
t_drive   = 15;
t_driven  = 38;
c_dist    = frc_chain_center_dist(t_drive, t_driven, links = 66);
p_motor   = [-frc_in(3.1), -frc_in(0.45)];
p_axle    = p_motor + c_dist * [cos(11), sin(11)];
z_chain   = FRC_PLATE_1_8 + 14.0;

part("Shooter Side Plate", material="6061-Al", process="cnc", thickness=FRC_PLATE_1_8)
    color([0.82, 0.84, 0.87])
        linear_extrude(height=FRC_PLATE_1_8, convexity=10)
            difference() {
                frc_rounded_rect_2d(frc_in(11), frc_in(5.5), r=6.35);
                translate(p_motor) frc_kraken_x60_mount_2d();
                translate(p_axle)  frc_bearing_bore_2d();
            }

// Kraken X60 bolted down with four #10-32 x 3/8" button-head screws + 15T #25 drive sprocket
translate([p_motor[0], p_motor[1], 0]) frc_motor_kraken_x60();
translate(p_motor) frc_motor_bolts(plate_t = FRC_PLATE_1_8, length_in = 0.375);
translate([p_motor[0], p_motor[1], z_chain])
    frc_sprocket_25(teeth = t_drive, bore_type = "spline_xs", hub_h = 5.0,
                    phase_deg = frc_chain_sprocket1_angle(p_motor, t_drive, p_axle, t_driven));

// Driven 1/2" hollow hex axle, flanged bearing, spacer, and 38T #25 sprocket
translate([p_axle[0], p_axle[1], FRC_PLATE_1_8]) mirror([0, 0, 1]) frc_flanged_hex_bearing();
translate([p_axle[0], p_axle[1], -frc_in(0.5)])  frc_hex_shaft(length = frc_in(2.75), nominal_in = 0.5);
translate([p_axle[0], p_axle[1], FRC_PLATE_1_8 + 1.65])
    frc_hex_spacer(length_in = (z_chain - FRC_PLATE_1_8 - 1.75) / 25.4);
translate([p_axle[0], p_axle[1], z_chain])
    frc_sprocket_25(teeth = t_driven, bore_type = "hex", bore_in = 0.5, color = REBELS_RED,
                    phase_deg = frc_chain_sprocket2_angle(p_motor, t_drive, p_axle, t_driven));

// 66-link ANSI #25 (1/4" pitch) roller chain
frc_roller_chain_25(p_motor, t_drive, p_axle, t_driven, z = z_chain);
```

- **Why `15T → 38T` (`2.53:1`)?** Because `15` and `38` share no common factors (*hunting-tooth ratio*), chain links cycle evenly across every tooth to reduce wear while stepping a `6,000 RPM` (revolutions per minute) Kraken X60 down to `2,368 RPM` with `2.53×` torque. `frc_chain_center_dist(..., links = 66)` places the driven axle at the exact spacing for an even 66-link loop — no half-link needed.
- **Why `3/8"` (`0.375"`) screws?** Through a `1/8"` (`0.125"`) plate, a `3/8"` screw threads `0.250"` into the Kraken X60's `0.250"`-deep blind `#10-32` holes without bottoming out.

Try these actions next:
1. Press **F5** to preview your model.
2. Select **File → Export → Export Promo Studio Render...** for a fast presentation image.
3. Select **File → Export → Export Cinema Render (Blender Cycles)...** for a photorealistic render (requires Blender).
4. Select **Window → Connect AI Assistants (MCP Setup)...** to connect Antigravity, Claude, or ChatGPT.

> **Compatibility note:** `libraries/frc/units.scad` includes a passthrough `part()` helper so files that call `include <frc/all.scad>` still load in regular OpenSCAD. To extract BOM and engineering metadata in OpenSCAD FRC, turn on `part` under **Preferences → Features** (or pass `--enable=part`). Passing `--mcp` turns it on automatically.

---

## New to CAD or Robotics? Quick Glossary

If you are seeing some of these abbreviations for the first time, start here. See the full glossary in [doc/FRC_GUIDE.md](doc/FRC_GUIDE.md#7-glossary-of-robotics-cad-fabrication--ai-terms).

| Term / Acronym | Plain-English Meaning |
| --- | --- |
| **Parametric CAD** | 3D design driven by named variables and math. Change one number (like tube length), and every connected hole updates automatically. |
| **COTS** | **Commercial Off-The-Shelf** — standard motors, bearings, screws, and parts you buy from vendors instead of making in your shop. |
| **BOM** | **Bill of Materials** — a shopping and build list showing every part name, quantity, material, vendor, and weight. |
| **CoG** | **Center of Gravity** — the balance point of your robot. Keeping the CoG low helps prevent tipping during fast turns or climbs. |
| **CNC & DXF** | **Computer Numerical Control** machines (routers, mills, lasers, waterjets) cut flat parts from **Drawing Exchange Format** (`.dxf`) 2D outline files. |
| **3DP & STL / 3MF** | **Three-Dimensional Printing** uses mesh files such as Standard Triangle Language (`.stl`) or 3D Manufacturing Format (`.3mf`) that a slicer turns into printer toolpaths. |
| **STEP** | **Standard for the Exchange of Product Data** (`.step`/`.stp`) — the exact 3D model format most robotics vendors provide for downloads. |
| **Manifold / Watertight** | A completely sealed 3D solid with no holes, flipped faces, or paper-thin walls. Imagine filling it with water so none leaks out. |
| **Kerf & Dogbone Relief** | *Kerf* is the width of material removed by a cutting tool. A *dogbone* (or T-bone) relief adds a tiny rounded notch at an inside 90° corner so a square tube fits flush past a round router bit. |
| **MCP** | **Model Context Protocol** — a standard way for AI assistants to call local tools like OpenSCAD FRC directly and safely. |

---

## Documentation

- **[FRC User Guide (`doc/FRC_GUIDE.md`)](doc/FRC_GUIDE.md)** — `part()` metadata, BOM/CoG, collision and perimeter checks, CNC plate DXFs, STEP import/export, Studio and Blender Cycles Cinema renders, AI MCP setup, CLI flags, and the full student glossary.
- **[Bundled FRC Library (`libraries/frc/README.md`)](libraries/frc/README.md)** — Complete module reference for `units`, `patterns`, `tubing`, `motors`, `gearboxes`, `swerve`, `motion`, `fasteners`, `electronics`, `pneumatics`, `banner`, and `rebels`.
- **[Antigravity Plugin (`antigravity-plugin/openscad-frc/README.md`)](antigravity-plugin/openscad-frc/README.md)** — Interactive Three.js 3D Viewer side panel, live desktop GUI bridge, and optional external CAD bridge hook.
- **[Upstream OpenSCAD Manual](https://en.wikibooks.org/wiki/OpenSCAD_User_Manual)** — Language syntax, Constructive Solid Geometry (CSG) primitives, and 2D-to-3D extrusions.

### Built-In Rules for AI Bots

Every AI assistant connected to this repository or its MCP server receives consistent FRC CAD and engineering rules automatically:

- **Repository rule files:** [AGENTS.md](AGENTS.md) (shared rules for Codex/ChatGPT, Antigravity, Windsurf, and Cline), [CLAUDE.md](CLAUDE.md) (Claude Code), [.github/copilot-instructions.md](.github/copilot-instructions.md) (GitHub Copilot), and [.cursor/rules/openscad-frc.mdc](.cursor/rules/openscad-frc.mdc) (Cursor). You can copy `AGENTS.md` or `CLAUDE.md` into your own team's robot CAD repository.
- **Live MCP `initialize.instructions`:** All three MCP entrypoints (`openscad --mcp`, `GuiMcpServer`, and `openscad_mcp_launcher.py`) send workflow rules automatically when an AI client connects.

---

## Building from Source

Clone the repository recursively so the `manifold` and `Clipper2` submodules download with the source code:

```bash
git clone --recursive https://github.com/minupla/openscad-frc.git
cd openscad-frc
```

### Windows (MSYS2 UCRT64)
```bash
# Install dependencies via MSYS2 UCRT64 (see scripts/msys2-install-dependencies.sh)
cmake -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DEXPERIMENTAL=ON \
  -DSNAPSHOT=ON \
  -DENABLE_OCCT=ON
cmake --build build -j4
./build/OpenSCADUnitTests.exe
```

### Linux (Ubuntu 24.04 Qt6 + OCCT)
```bash
sudo USE_QT6=1 ./scripts/uni-get-dependencies.sh qt6
cmake -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DEXPERIMENTAL=ON \
  -DSNAPSHOT=ON \
  -DUSE_QT6=ON \
  -DENABLE_OCCT=ON
cmake --build build -j$(nproc)
xvfb-run -a ./build/OpenSCADUnitTests
```

### macOS (Apple Silicon Qt6 + OCCT)
```bash
./scripts/macosx-build-homebrew.sh
brew install cmake ninja opencascade bison flex
export PATH="$(brew --prefix bison)/bin:$(brew --prefix flex)/bin:$PATH"
cmake -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DEXPERIMENTAL=ON \
  -DSNAPSHOT=ON \
  -DUSE_QT6=ON \
  -DENABLE_OCCT=ON \
  -DCMAKE_PREFIX_PATH="$(brew --prefix qt);$(brew --prefix opencascade)"
cmake --build build -j$(sysctl -n hw.ncpu)
./build/OpenSCADUnitTests
```

---

## Upstream Attribution & License

OpenSCAD FRC builds on top of the open-source [OpenSCAD](https://github.com/openscad/openscad) project (© The OpenSCAD Developers) and uses the **GNU General Public License v2.0 or later** — see [COPYING](COPYING).

Built for the FRC community by Team 2702 Rebels mentors and contributors. Good luck this season!
