[![OpenSCAD FRC Builds & Releases](https://github.com/minupla/openscad-frc/actions/workflows/frc-release.yml/badge.svg?branch=master)](https://github.com/minupla/openscad-frc/actions/workflows/frc-release.yml)
[![License: GPL v2+](https://img.shields.io/badge/License-GPL%20v2%2B-blue.svg)](COPYING)

# OpenSCAD FRC

**OpenSCAD FRC** is a FIRST Robotics Competition (FRC)–focused fork of [OpenSCAD](https://www.openscad.org/) built for rapid parametric mechanism design, automated manufacturing checks, photorealistic renders, and native AI assistant workflows.

It remains 100% compatible with standard OpenSCAD scripts while adding engineering tools FRC teams actually use during build season.

---

## Highlights

- **First-class `part()` Metadata & BOM / Mass / CoG** — Tag plates, 3D prints, and COTS components with `material`, `process`, `thickness`, `infill`, `mass_g`, and `vendor`. Export grouped Markdown/CSV BOMs and world-space Center of Gravity, with built-in densities and custom XML `.sldmat` material library support.
- **FRC Engineering Audits** — Broad-phase + exact Manifold interference/clearance checks and frame-perimeter / extension-envelope / height / carpet-grounding verification.
- **Layered CNC / Laser / Waterjet DXF & SVG Export** — Automatically orients `process="cnc"` plates and exports layered DXFs (`OUTLINE`, `THROUGH_HOLES`, `POCKET_<depth>`, `BACK_POCKET_<depth>`) with kerf compensation and dogbone/T-bone corner reliefs.
- **OpenCASCADE STEP (`.step`/`.stp`) I/O & Manifold Repair** — Optional OCCT support for per-face colored STEP import and coplanar-unified AP214 export, paired with a 4-stage PolySet-to-Manifold repair pipeline for imported CAD meshes.
- **Bundled `libraries/frc/` COTS & Hole-Pattern Library** — Ready-to-use parametric box tubing, gussets, brushless motors, hex shafts/bearings/pulleys/gears, fasteners, electronics envelopes, bumper segments, and FIRST Blue Banner graphics.
- **Studio & Cycles Cinema Renders** — Real-time GPU **StudioRenderer v2** (AgX look, Fresnel polycarbonate glass, contact shadows, SSAA) plus optional headless **Blender Cycles (RTX OptiX)** path-tracing right from **File → Export → Export Cinema Render (Blender Cycles)...** or MCP `render_cinema`.
- **One-Click AI Assistant (MCP) Integration** — Built-in **Window → Connect AI Assistants (MCP Setup)...** dialog with loopback-secured Live GUI control (`127.0.0.1:27183/mcp`) and setup/install helpers for:
  - **Antigravity** (interactive Three.js 3D Viewer sidecar + live GUI sync)
  - **Claude Desktop & Claude Code**
  - **ChatGPT Desktop / OpenAI Codex CLI**
  - **ChatGPT Web / Developer Mode** (token-authenticated Streamable HTTP + Cloudflare Tunnel guide)
  - **Cursor, VS Code, Windsurf, Cline**, and other stdio MCP clients

---

## Quick Start

Create a new `.scad` file and include the bundled FRC library:

```scad
include <frc/all.scad>

part("Shooter Side Plate", material="6061-Al", process="cnc", thickness=FRC_PLATE_1_8)
    linear_extrude(height=FRC_PLATE_1_8, convexity=10)
        difference() {
            frc_rounded_rect_2d(frc_in(10), frc_in(5), r=6.35);
            translate([-frc_in(3), 0]) frc_kraken_x60_mount_2d();
            translate([frc_in(2), frc_in(1)]) frc_bearing_bore_2d();
            translate([-frc_in(0.5), 0]) frc_hex_bore_2d(0.5);
        }

translate([-frc_in(3), 0, FRC_PLATE_1_8]) frc_motor_kraken_x60();
translate([frc_in(2), frc_in(1), 0]) frc_flanged_hex_bearing();
```

Press **F5** to preview, **File → Export → Export Promo Studio Render...** for a fast studio shot, **File → Export → Export Cinema Render (Blender Cycles)...** for a path-traced hero render, or **Window → Connect AI Assistants (MCP Setup)...** to wire up Antigravity, Claude, or ChatGPT.

> **Compatibility note:** `libraries/frc/units.scad` provides a passthrough `part()` shim so designs using `include <frc/all.scad>` still load cleanly in stock OpenSCAD. Enable `part` in **Preferences → Features** (or `--enable=part`) for native metadata extraction in OpenSCAD FRC; `--mcp` enables it automatically.

---

## Documentation

- **[FRC User Guide (`doc/FRC_GUIDE.md`)](doc/FRC_GUIDE.md)** — `part()` metadata, BOM/CoG, collision & perimeter checks, CNC plate DXFs, STEP I/O, Studio & Blender Cycles Cinema renders, AI MCP setup, and CLI reference.
- **[Bundled FRC Library (`libraries/frc/README.md`)](libraries/frc/README.md)** — Complete module reference for `units`, `patterns`, `tubing`, `motors`, `motion`, `fasteners`, `electronics`, `banner`, and `rebels`.
- **[Antigravity Plugin (`antigravity-plugin/openscad-frc/README.md`)](antigravity-plugin/openscad-frc/README.md)** — Three.js 3D Viewer sidecar, live desktop GUI bridge, and optional external CAD bridge hook.
- **[Upstream OpenSCAD Manual](https://en.wikibooks.org/wiki/OpenSCAD_User_Manual)** — Language syntax, CSG primitives, and extrusions.

### Built-In Rules for AI Bots

Every AI assistant connected to this repo or its MCP server automatically receives consistent FRC CAD & engineering rules:

- **Repository rule files:** [AGENTS.md](AGENTS.md) (canonical — Codex/ChatGPT, Antigravity, Windsurf, Cline), [CLAUDE.md](CLAUDE.md) (Claude Code), [.github/copilot-instructions.md](.github/copilot-instructions.md) (GitHub Copilot), and [.cursor/rules/openscad-frc.mdc](.cursor/rules/openscad-frc.mdc) (Cursor). Teams can copy `AGENTS.md` / `CLAUDE.md` into their own robot CAD repositories.
- **Live MCP `initialize.instructions`:** All three MCP entrypoints (`openscad --mcp`, `GuiMcpServer`, and `openscad_mcp_launcher.py`) advertise workflow rules directly during the MCP handshake.

---

## Building from Source

Clone recursively so `manifold` and `Clipper2` submodules are included:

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
brew install cmake ninja boost cgal eigen glew opencsg lib3mf libzip \
  double-conversion cairo harfbuzz fontconfig freetype glib qt@6 \
  qscintilla2 tbb opencascade pkg-config bison flex
cmake -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DEXPERIMENTAL=ON \
  -DSNAPSHOT=ON \
  -DUSE_QT6=ON \
  -DENABLE_OCCT=ON \
  -DCMAKE_PREFIX_PATH="$(brew --prefix qt@6);$(brew --prefix opencascade)"
cmake --build build -j$(sysctl -n hw.ncpu)
./build/OpenSCADUnitTests
```

---

## Upstream Attribution & License

OpenSCAD FRC builds on top of the open-source [OpenSCAD](https://github.com/openscad/openscad) project (© The OpenSCAD Developers) and is licensed under the **GNU General Public License v2.0 or later** — see [COPYING](COPYING).

Built for the FRC community by Team 2702 Rebels mentors and contributors. Good luck this season!
