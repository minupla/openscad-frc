#!/usr/bin/env python3
"""Unified Antigravity MCP App multiplexer for OpenSCAD FRC.

Wraps the headless `openscad --mcp` JSON-RPC stdio server and adds:
  - MCP App 3D Viewer UI resource (`ui://openscad-frc/viewer.html`)
  - `open_3d_viewer` tool with `aux_pane` and `global` entrypoints
  - Pure-Python binary STL -> multi-node binary glTF 2.0 (`.glb`) packer
  - App-only chunked binary streaming (`_app_fetch_scene_chunk`, `_app_load_model`, `_app_sync_live_gui`)
  - Loopback HTTP bridge to the live OpenSCAD desktop GUI MCP server (`gui_*` tools)
  - Optional dynamic loading of `external_cad_bridge.py` (installed separately beside this script)
"""

from __future__ import annotations

import argparse
import base64
from collections import OrderedDict
import hmac
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import math
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
from typing import Any
import urllib.error
import urllib.request
import uuid

VIEWER_RESOURCE_URI = "ui://openscad-frc/viewer.html"
VIEWER_MIME_TYPE = "text/html;profile=mcp-app"
CHUNK_RAW_BYTES = 384 * 1024  # 384 KiB raw -> ~512 KiB base64 (< 1 MiB MCP limit)
MAX_CACHED_SCENES = 8
DEFAULT_GUI_MCP_PORT = 27183
DEFAULT_HTTP_MCP_PORT = 27184
RESERVED_LOCAL_PORTS = {18789, 18790, 11434}

# Optional external CAD converter bridge installed separately in server/
EXT_BRIDGE = None
_EXT_EXTS: set[str] = set()
_SERVER_DIR = str(Path(__file__).resolve().parent)
if _SERVER_DIR not in sys.path:
    sys.path.insert(0, _SERVER_DIR)
try:
    import external_cad_bridge as _ext_mod  # type: ignore[import-not-found]

    EXT_BRIDGE = _ext_mod
    _EXT_EXTS = {str(e).lower() for e in getattr(_ext_mod, "SUPPORTED_EXTENSIONS", set())}
except Exception:
    EXT_BRIDGE = None
    _EXT_EXTS = set()


def find_openscad_binary() -> str:
    env_bin = os.environ.get("OPENSCAD_FRC_BIN", "").strip()
    if env_bin and Path(env_bin).is_file():
        return env_bin

    plugin_root = Path(__file__).resolve().parent.parent
    candidates: list[Path] = []
    if sys.platform == "win32":
        candidates.extend([
            plugin_root / "bin" / "openscad.exe",
            Path(os.environ.get("LOCALAPPDATA", "")) / "Programs" / "OpenSCAD-FRC" / "openscad.exe",
            Path(r"C:\Program Files\OpenSCAD-FRC\openscad.exe"),
            Path.home() / "builds" / "openscad-ucrt64" / "openscad.exe",
            Path.home() / "build" / "openscad-ucrt64" / "openscad.exe",
        ])
    elif sys.platform == "darwin":
        candidates.extend([
            plugin_root / "bin" / "openscad",
            Path("/Applications/OpenSCAD-FRC.app/Contents/MacOS/OpenSCAD"),
            Path.home() / "Applications" / "OpenSCAD-FRC.app" / "Contents" / "MacOS" / "OpenSCAD",
            Path("/Applications/OpenSCAD.app/Contents/MacOS/OpenSCAD"),
        ])
    else:
        candidates.extend([
            plugin_root / "bin" / "openscad",
            Path("/opt/openscad-frc/bin/openscad"),
            Path.home() / ".local" / "bin" / "openscad-frc",
            Path.home() / "build" / "openscad-linux" / "openscad",
        ])

    for candidate in candidates:
        if str(candidate) and candidate.is_file():
            return str(candidate)

    for name in ("openscad-frc", "openscad", "openscad.exe", "openscad.com"):
        found = shutil.which(name)
        if found:
            return found

    raise FileNotFoundError(
        "Could not locate OpenSCAD FRC binary. Set OPENSCAD_FRC_BIN, place it under "
        f"{plugin_root / 'bin'}, or install OpenSCAD FRC onto PATH."
    )


def _prepend_path(env: dict[str, str], entry: str) -> None:
    if not entry:
        return
    current = env.get("PATH", "")
    parts = current.split(os.pathsep) if current else []
    if not any(p.lower() == entry.lower() for p in parts):
        env["PATH"] = entry + (os.pathsep + current if current else "")


def _json_result(payload: dict[str, Any], is_error: bool = False) -> dict[str, Any]:
    text = json.dumps(payload)
    return {
        "content": [{"type": "text", "text": text}],
        "structuredContent": payload,
        "isError": is_error,
    }


def _material_style(material: str, name: str = "", default_color: list[float] | None = None) -> tuple[list[float], float, float, bool]:
    """Return (rgba, metallic, roughness, is_blend)."""
    key = f"{material} {name}".lower()
    if any(k in key for k in ("polycarbonate", "lexan", "acrylic", "plexiglass", "glass", "window")):
        return [0.78, 0.90, 0.98, 0.28], 0.05, 0.08, True
    if any(k in key for k in ("7075", "6061", "5052", "6063", "4032", "al", "aluminum", "aluminium")):
        return default_color or [0.76, 0.79, 0.84, 1.0], 0.82, 0.30, False
    if any(k in key for k in ("stainless", "steel", "titanium")):
        return default_color or [0.58, 0.62, 0.67, 1.0], 0.88, 0.28, False
    if any(k in key for k in ("carbon", "cf")):
        return default_color or [0.16, 0.17, 0.20, 1.0], 0.30, 0.42, False
    if any(k in key for k in ("pla", "petg", "abs", "nylon", "tpu", "delrin", "hdpe", "uhmw", "3dp")):
        return default_color or [0.22, 0.48, 0.86, 1.0], 0.04, 0.56, False
    if default_color is not None and len(default_color) == 4:
        return default_color, 0.20, 0.48, default_color[3] < 0.95
    return [0.68, 0.74, 0.82, 1.0], 0.25, 0.45, False


def _parse_binary_stl(stl_path: Path) -> tuple[bytes, bytes, int, list[float], list[float]]:
    """Parse binary STL (or ASCII fallback) into packed float32 (pos, norm, tri_count, vmin, vmax)."""
    data = stl_path.read_bytes()
    positions: list[float] = []
    normals: list[float] = []
    vmin = [float("inf"), float("inf"), float("inf")]
    vmax = [float("-inf"), float("-inf"), float("-inf")]

    def push_tri(nx: float, ny: float, nz: float, v1: tuple[float, float, float], v2: tuple[float, float, float], v3: tuple[float, float, float]) -> None:
        if nx == 0.0 and ny == 0.0 and nz == 0.0:
            ux, uy, uz = v2[0] - v1[0], v2[1] - v1[1], v2[2] - v1[2]
            vx, vy, vz = v3[0] - v1[0], v3[1] - v1[1], v3[2] - v1[2]
            nx, ny, nz = uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx
            ln = math.sqrt(nx * nx + ny * ny + nz * nz)
            if ln > 1e-12:
                nx, ny, nz = nx / ln, ny / ln, nz / ln
            else:
                nx, ny, nz = 0.0, 0.0, 1.0
        for v in (v1, v2, v3):
            positions.extend(v)
            normals.extend((nx, ny, nz))
            for i in range(3):
                if v[i] < vmin[i]:
                    vmin[i] = v[i]
                if v[i] > vmax[i]:
                    vmax[i] = v[i]

    is_bin = False
    if len(data) >= 84:
        tri_count = struct.unpack_from("<I", data, 80)[0]
        if 84 + tri_count * 50 == len(data):
            is_bin = True
            offset = 84
            for _ in range(tri_count):
                vals = struct.unpack_from("<12fH", data, offset)
                offset += 50
                push_tri(vals[0], vals[1], vals[2], (vals[3], vals[4], vals[5]), (vals[6], vals[7], vals[8]), (vals[9], vals[10], vals[11]))

    if not is_bin:
        text = data.decode("utf-8", errors="ignore")
        cur_n = (0.0, 0.0, 0.0)
        verts: list[tuple[float, float, float]] = []
        for raw_line in text.splitlines():
            line = raw_line.strip()
            if line.startswith("facet normal"):
                parts = line.split()
                if len(parts) >= 5:
                    cur_n = (float(parts[2]), float(parts[3]), float(parts[4]))
                verts = []
            elif line.startswith("vertex"):
                parts = line.split()
                if len(parts) >= 4:
                    verts.append((float(parts[1]), float(parts[2]), float(parts[3])))
                    if len(verts) == 3:
                        push_tri(cur_n[0], cur_n[1], cur_n[2], verts[0], verts[1], verts[2])
                        verts = []

    count = len(positions) // 3
    if count == 0:
        vmin = [0.0, 0.0, 0.0]
        vmax = [0.0, 0.0, 0.0]
    pos_bytes = struct.pack(f"<{len(positions)}f", *positions) if positions else b""
    norm_bytes = struct.pack(f"<{len(normals)}f", *normals) if normals else b""
    return pos_bytes, norm_bytes, count, vmin, vmax


def _pack_glb(parts: list[dict[str, Any]]) -> bytes:
    """Pack list of part dicts into a valid binary glTF 2.0 (.glb) container.

    Each part dict has: name, pos_bytes, norm_bytes, vertex_count, vmin, vmax,
    rgba, metallic, roughness, is_blend, extras.
    """
    bin_buf = bytearray()
    buffer_views: list[dict[str, Any]] = []
    accessors: list[dict[str, Any]] = []
    materials: list[dict[str, Any]] = []
    meshes: list[dict[str, Any]] = []
    nodes: list[dict[str, Any]] = []
    scene_nodes: list[int] = []

    for part in parts:
        vcount = int(part["vertex_count"])
        if vcount == 0:
            continue
        while len(bin_buf) % 4 != 0:
            bin_buf.append(0)
        pos_off = len(bin_buf)
        bin_buf.extend(part["pos_bytes"])
        pos_len = len(part["pos_bytes"])

        while len(bin_buf) % 4 != 0:
            bin_buf.append(0)
        norm_off = len(bin_buf)
        bin_buf.extend(part["norm_bytes"])
        norm_len = len(part["norm_bytes"])

        bv_pos = len(buffer_views)
        buffer_views.append({"buffer": 0, "byteOffset": pos_off, "byteLength": pos_len, "target": 34962})
        bv_norm = len(buffer_views)
        buffer_views.append({"buffer": 0, "byteOffset": norm_off, "byteLength": norm_len, "target": 34962})

        acc_pos = len(accessors)
        accessors.append({
            "bufferView": bv_pos,
            "componentType": 5126,
            "count": vcount,
            "type": "VEC3",
            "min": [float(x) for x in part["vmin"]],
            "max": [float(x) for x in part["vmax"]],
        })
        acc_norm = len(accessors)
        accessors.append({
            "bufferView": bv_norm,
            "componentType": 5126,
            "count": vcount,
            "type": "VEC3",
        })

        mat_idx = len(materials)
        mat: dict[str, Any] = {
            "name": str(part.get("name", f"mat_{mat_idx}")),
            "pbrMetallicRoughness": {
                "baseColorFactor": [float(x) for x in part["rgba"]],
                "metallicFactor": float(part["metallic"]),
                "roughnessFactor": float(part["roughness"]),
            },
            "doubleSided": True,
        }
        if part.get("is_blend"):
            mat["alphaMode"] = "BLEND"
        materials.append(mat)

        mesh_idx = len(meshes)
        meshes.append({
            "name": str(part["name"]),
            "primitives": [{
                "attributes": {"POSITION": acc_pos, "NORMAL": acc_norm},
                "material": mat_idx,
                "mode": 4,
            }],
        })

        node_idx = len(nodes)
        nodes.append({
            "name": str(part["name"]),
            "mesh": mesh_idx,
            "extras": part.get("extras", {}),
        })
        scene_nodes.append(node_idx)

    gltf: dict[str, Any] = {
        "asset": {"version": "2.0", "generator": "openscad-frc-mcp-app"},
        "scene": 0,
        "scenes": [{"nodes": scene_nodes}],
        "nodes": nodes,
        "meshes": meshes,
        "materials": materials,
        "accessors": accessors,
        "bufferViews": buffer_views,
        "buffers": [{"byteLength": len(bin_buf)}],
    }

    json_bytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    while len(json_bytes) % 4 != 0:
        json_bytes += b" "
    while len(bin_buf) % 4 != 0:
        bin_buf.append(0)

    total_len = 12 + 8 + len(json_bytes) + 8 + len(bin_buf)
    header = struct.pack("<4sII", b"glTF", 2, total_len)
    json_chunk = struct.pack("<II", len(json_bytes), 0x4E4F534A) + json_bytes
    bin_chunk = struct.pack("<II", len(bin_buf), 0x004E4942) + bytes(bin_buf)
    return header + json_chunk + bin_chunk


def _make_box_part(name: str, x0: float, y0: float, z0: float, x1: float, y1: float, z1: float,
                   rgba: list[float], metallic: float, roughness: float, is_blend: bool, extras: dict[str, Any]) -> dict[str, Any]:
    corners = [
        (x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
        (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1),
    ]
    faces = [
        ((0, 0, -1), (0, 3, 2), (0, 2, 1)),
        ((0, 0, 1), (4, 5, 6), (4, 6, 7)),
        ((0, -1, 0), (0, 1, 5), (0, 5, 4)),
        ((0, 1, 0), (3, 7, 6), (3, 6, 2)),
        ((-1, 0, 0), (0, 4, 7), (0, 7, 3)),
        ((1, 0, 0), (1, 2, 6), (1, 6, 5)),
    ]
    pos: list[float] = []
    nrm: list[float] = []
    for n, t1, t2 in faces:
        for tri in (t1, t2):
            for idx in tri:
                pos.extend(corners[idx])
                nrm.extend(n)
    return {
        "name": name,
        "pos_bytes": struct.pack(f"<{len(pos)}f", *pos),
        "norm_bytes": struct.pack(f"<{len(nrm)}f", *nrm),
        "vertex_count": len(pos) // 3,
        "vmin": [x0, y0, z0],
        "vmax": [x1, y1, z1],
        "rgba": rgba,
        "metallic": metallic,
        "roughness": roughness,
        "is_blend": is_blend,
        "extras": extras,
    }


def _make_cylinder_part(name: str, cx: float, cy: float, z0: float, z1: float, radius: float, segs: int,
                        rgba: list[float], metallic: float, roughness: float, is_blend: bool, extras: dict[str, Any]) -> dict[str, Any]:
    pos: list[float] = []
    nrm: list[float] = []
    for i in range(segs):
        a0 = (i / segs) * math.tau
        a1 = ((i + 1) / segs) * math.tau
        c0, s0 = math.cos(a0), math.sin(a0)
        c1, s1 = math.cos(a1), math.sin(a1)
        p00 = (cx + radius * c0, cy + radius * s0, z0)
        p10 = (cx + radius * c1, cy + radius * s1, z0)
        p11 = (cx + radius * c1, cy + radius * s1, z1)
        p01 = (cx + radius * c0, cy + radius * s0, z1)
        for v, nv in ((p00, (c0, s0, 0)), (p10, (c1, s1, 0)), (p11, (c1, s1, 0)),
                      (p00, (c0, s0, 0)), (p11, (c1, s1, 0)), (p01, (c0, s0, 0))):
            pos.extend(v)
            nrm.extend(nv)
        for v in ((cx, cy, z1), p01, p11):
            pos.extend(v)
            nrm.extend((0.0, 0.0, 1.0))
        for v in ((cx, cy, z0), p10, p00):
            pos.extend(v)
            nrm.extend((0.0, 0.0, -1.0))
    return {
        "name": name,
        "pos_bytes": struct.pack(f"<{len(pos)}f", *pos),
        "norm_bytes": struct.pack(f"<{len(nrm)}f", *nrm),
        "vertex_count": len(pos) // 3,
        "vmin": [cx - radius, cy - radius, z0],
        "vmax": [cx + radius, cy + radius, z1],
        "rgba": rgba,
        "metallic": metallic,
        "roughness": roughness,
        "is_blend": is_blend,
        "extras": extras,
    }


def _build_demo_scene() -> tuple[bytes, dict[str, Any]]:
    parts = [
        _make_box_part(
            "base_plate", -120, -80, 0, 120, 80, 6.35,
            [0.76, 0.79, 0.84, 1.0], 0.82, 0.30, False,
            {"part_name": "base_plate", "material": "6061-Al", "process": "cnc", "mass_g": 658.4},
        ),
        _make_box_part(
            "side_rail_left", -120, -80, 6.35, -94.6, 80, 57.15,
            [0.18, 0.20, 0.25, 1.0], 0.75, 0.34, False,
            {"part_name": "side_rail_left", "material": "6061-Al", "process": "cnc", "mass_g": 212.0},
        ),
        _make_box_part(
            "side_rail_right", 94.6, -80, 6.35, 120, 80, 57.15,
            [0.18, 0.20, 0.25, 1.0], 0.75, 0.34, False,
            {"part_name": "side_rail_right", "material": "6061-Al", "process": "cnc", "mass_g": 212.0},
        ),
        _make_cylinder_part(
            "intake_roller", 0, 0, 6.35, 62.0, 28.0, 32,
            [0.18, 0.56, 0.92, 1.0], 0.05, 0.55, False,
            {"part_name": "intake_roller", "material": "PETG", "process": "3dp", "mass_g": 94.2},
        ),
        _make_box_part(
            "polycarb_guard", -94.6, -78, 6.35, 94.6, -72, 86.0,
            [0.78, 0.90, 0.98, 0.28], 0.05, 0.08, True,
            {"part_name": "polycarb_guard", "material": "Polycarbonate", "process": "cnc", "mass_g": 108.5},
        ),
    ]
    glb = _pack_glb(parts)
    meta = {
        "title": "Demo Mechanism (OpenSCAD FRC)",
        "subtitle": "Procedural demo — enter a path or sync live GUI",
        "total_mass_g": 1285.1,
        "parts": [p["extras"] | {"name": p["name"], "qty": 1} for p in parts],
        "collisions": [],
    }
    return glb, meta


def _discover_gui_endpoint() -> tuple[str, int] | None:
    discovery = Path(tempfile.gettempdir()) / "openscad-gui-mcp.json"
    if discovery.is_file():
        try:
            data = json.loads(discovery.read_text(encoding="utf-8"))
            port = int(data.get("port", DEFAULT_GUI_MCP_PORT))
            endpoint = str(data.get("endpoint") or f"http://127.0.0.1:{port}/mcp")
            return endpoint, port
        except Exception:
            pass
    return f"http://127.0.0.1:{DEFAULT_GUI_MCP_PORT}/mcp", DEFAULT_GUI_MCP_PORT


def _call_live_gui(tool_name: str, arguments: dict[str, Any], timeout_s: float = 10.0) -> dict[str, Any]:
    info = _discover_gui_endpoint()
    if info is None:
        return {"ok": False, "error": "Live OpenSCAD GUI discovery unavailable"}
    endpoint, port = info
    payload = json.dumps({
        "jsonrpc": "2.0",
        "id": 1,
        "method": "tools/call",
        "params": {"name": tool_name, "arguments": arguments},
    }).encode("utf-8")
    req = urllib.request.Request(
        endpoint,
        data=payload,
        headers={"Content-Type": "application/json", "Host": f"127.0.0.1:{port}"},
        method="POST",
    )
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
    try:
        with opener.open(req, timeout=timeout_s) as resp:
            body = json.loads(resp.read().decode("utf-8"))
    except urllib.error.URLError as exc:
        return {"ok": False, "error": f"Live OpenSCAD GUI not reachable at {endpoint}: {exc.reason}"}
    except Exception as exc:
        return {"ok": False, "error": f"Live OpenSCAD GUI request failed: {exc}"}

    if "error" in body:
        return {"ok": False, "error": body["error"].get("message", str(body["error"]))}
    result = body.get("result", {})
    txt = ""
    for item in result.get("content", []):
        if item.get("type") == "text":
            txt = item.get("text", "")
            break
    if txt:
        try:
            parsed = json.loads(txt)
            if isinstance(parsed, dict):
                parsed.setdefault("ok", not bool(result.get("isError")))
                parsed.setdefault("port", port)
                return parsed
        except json.JSONDecodeError:
            pass
    return {"ok": not bool(result.get("isError")), "port": port, "raw": txt}


class Multiplexer:
    def __init__(self, child_cmd: list[str], child_env: dict[str, str]) -> None:
        self._child_cmd = child_cmd
        self._child_env = child_env
        self._child: subprocess.Popen[str] | None = None
        self._child_lock = threading.Lock()
        self._req_id = 100
        self._scenes: OrderedDict[str, bytes] = OrderedDict()
        self._viewer_html_path = Path(__file__).resolve().parent.parent / "assets" / "viewer.html"

    def _ensure_child(self) -> subprocess.Popen[str]:
        if self._child is None or self._child.poll() is not None:
            self._child = subprocess.Popen(
                self._child_cmd,
                env=self._child_env,
                stdin=subprocess.PIPE,
                stdout=subprocess.PIPE,
                stderr=sys.stderr,
                text=True,
                bufsize=1,
            )
        return self._child

    def _call_child(self, method: str, params: dict[str, Any] | None = None) -> dict[str, Any]:
        with self._child_lock:
            proc = self._ensure_child()
            assert proc.stdin is not None and proc.stdout is not None
            self._req_id += 1
            cid = self._req_id
            msg: dict[str, Any] = {"jsonrpc": "2.0", "id": cid, "method": method}
            if params is not None:
                msg["params"] = params
            proc.stdin.write(json.dumps(msg) + "\n")
            proc.stdin.flush()
            while True:
                line = proc.stdout.readline()
                if not line:
                    raise RuntimeError("Headless OpenSCAD MCP child exited unexpectedly")
                line = line.strip()
                if not line:
                    continue
                try:
                    resp = json.loads(line)
                except json.JSONDecodeError:
                    continue
                if resp.get("id") == cid:
                    return resp

    def _call_child_tool(self, name: str, arguments: dict[str, Any]) -> dict[str, Any]:
        resp = self._call_child("tools/call", {"name": name, "arguments": arguments})
        if "error" in resp:
            return {"ok": False, "error": resp["error"].get("message", str(resp["error"]))}
        res = resp.get("result", {})
        txt = ""
        for item in res.get("content", []):
            if item.get("type") == "text":
                txt = item.get("text", "")
                break
        if txt:
            try:
                parsed = json.loads(txt)
                if isinstance(parsed, dict):
                    return parsed
            except json.JSONDecodeError:
                pass
        return {"ok": not bool(res.get("isError")), "raw": txt}

    def _store_scene(self, glb_bytes: bytes) -> tuple[str, int]:
        sid = uuid.uuid4().hex[:12]
        self._scenes[sid] = glb_bytes
        while len(self._scenes) > MAX_CACHED_SCENES:
            self._scenes.popitem(last=False)
        chunk_count = max(1, (len(glb_bytes) + CHUNK_RAW_BYTES - 1) // CHUNK_RAW_BYTES)
        return sid, chunk_count

    def _custom_tools(self) -> list[dict[str, Any]]:
        tools: list[dict[str, Any]] = [
            {
                "name": "open_3d_viewer",
                "description": "Open the interactive Three.js 3D CAD viewer sidecar for a .scad, .step/.stp, or supported external CAD file (or the active live GUI / demo scene when called with {}).",
                "inputSchema": {
                    "type": "object",
                    "properties": {
                        "file": {"type": "string", "description": "Optional path to .scad, .step/.stp, or external CAD file"},
                        "source": {"type": "string", "description": "Optional inline OpenSCAD source"},
                        "params": {"type": "object", "description": "Optional variable overrides"},
                        "configuration": {"type": "string", "description": "Optional assembly configuration"},
                        "filter": {"type": "string", "description": "Optional component name filter"},
                        "check_collisions": {"type": "boolean", "description": "Check pairwise part() interference (default true)"},
                    },
                },
                "_meta": {
                    "ui": {"resourceUri": VIEWER_RESOURCE_URI},
                    "com.google.antigravity/ui": {
                        "entrypoints": [
                            {
                                "type": "aux_pane",
                                "title": "OpenSCAD 3D Viewer",
                                "hideFloatingComposer": True,
                            },
                            {
                                "type": "global",
                                "title": "OpenSCAD 3D Viewer",
                            },
                        ]
                    },
                },
            },
            {
                "name": "convert_cad_to_scad",
                "description": "Convert an external CAD or STEP file into a standalone OpenSCAD (.scad) wrapper or parametric source file (uses optional external converter bridge when installed).",
                "inputSchema": {
                    "type": "object",
                    "required": ["file"],
                    "properties": {
                        "file": {"type": "string"},
                        "output": {"type": "string"},
                        "out_dir": {"type": "string"},
                        "geometry_mode": {"type": "string"},
                        "configuration": {"type": "string"},
                        "filter": {"type": "string"},
                        "split_parts": {"type": "boolean"},
                        "parametric_tolerance": {"type": "number"},
                    },
                },
            },
            {
                "name": "render_cinema",
                "description": "Path-trace photorealistic cinema renders of a .scad assembly via headless Blender Cycles (RTX OptiX GPU) with true IOR 1.586 Lexan refraction, Volume Absorption, crevice AO, HDRI lighting, laminated decals, 1000D Cordura bumper weave, satin Winner Banner cloth, compositor post-processing, and AgX color.",
                "inputSchema": {
                    "type": "object",
                    "required": ["scad", "views"],
                    "properties": {
                        "scad": {"type": "string", "description": "Path to .scad file"},
                        "views": {
                            "type": "array",
                            "items": {
                                "type": "object",
                                "properties": {
                                    "output": {"type": "string"},
                                    "width": {"type": "integer"},
                                    "height": {"type": "integer"},
                                    "samples": {"type": "integer"},
                                    "backdrop": {"type": "string", "enum": ["cinema_dark", "cinema_light", "transparent"]},
                                    "floor_style": {"type": "string", "enum": ["studio_concrete", "frc_carpet", "seamless"]},
                                    "hdri_name": {"type": "string", "description": "Built-in Blender studiolight EXR name or absolute .exr/.hdr path"},
                                    "hdri_rotation_deg": {"type": "number"},
                                    "hdri_strength": {"type": "number"},
                                    "postprocess": {"type": "boolean"},
                                    "camera": {"type": "string"},
                                    "fov": {"type": "number"},
                                    "fstop": {"type": "number"},
                                    "focus_point": {"description": "Optional [fx, fy, fz] mm focus point for DoF"},
                                    "projection": {"type": "string", "enum": ["p", "o"]},
                                    "floor_shadow": {"type": "boolean"},
                                    "crop_alpha": {"type": "boolean"},
                                    "decals": {"type": "array", "items": {"type": "object"}},
                                },
                            },
                            "description": "List of view objects: {output, width, height, samples, backdrop (cinema_dark|cinema_light|transparent), floor_style (studio_concrete|frc_carpet|seamless), hdri_name, hdri_rotation_deg, hdri_strength, postprocess, camera, fov, fstop, focus_point, projection (p|o), floor_shadow, crop_alpha, decals}",
                        },
                        "params": {"type": "object", "description": "Optional variable overrides"},
                        "decals": {
                            "type": "array",
                            "items": {"type": "object"},
                            "description": "Optional default planar vinyl/printed decals applied to all views unless overridden per view: {image, name, origin, u_axis, v_axis, width_mm, height_mm, roughness, coat_weight, double_sided}",
                        },
                    },
                },
            },
            {
                "name": "gui_get_session",
                "description": "Inspect the live OpenSCAD desktop GUI session (active file, errors/warnings, camera, $t).",
                "inputSchema": {"type": "object", "properties": {}},
            },
            {
                "name": "gui_capture_viewport",
                "description": "Capture the live OpenSCAD desktop GUI viewport as PNG (base64 and/or file path).",
                "inputSchema": {
                    "type": "object",
                    "properties": {
                        "max_dimension": {"type": "integer"},
                        "out_path": {"type": "string"},
                    },
                },
            },
            {
                "name": "gui_set_camera",
                "description": "Update the live OpenSCAD desktop GUI camera (vpt, vpr, vpd, vpf, projection, viewall).",
                "inputSchema": {
                    "type": "object",
                    "properties": {
                        "vpt": {"type": "array", "items": {"type": "number"}},
                        "vpr": {"type": "array", "items": {"type": "number"}},
                        "vpd": {"type": "number"},
                        "vpf": {"type": "number"},
                        "projection": {"type": "string"},
                        "viewall": {"type": "boolean"},
                    },
                },
            },
            {
                "name": "gui_set_animation_time",
                "description": "Scrub animation time $t (0..1) in the live OpenSCAD desktop GUI.",
                "inputSchema": {
                    "type": "object",
                    "required": ["t"],
                    "properties": {
                        "t": {"type": "number", "minimum": 0.0, "maximum": 1.0},
                        "capture": {"type": "boolean"},
                    },
                },
            },
            {
                "name": "gui_apply_source",
                "description": "Open a .scad file or replace the active editor buffer in the live OpenSCAD desktop GUI and preview.",
                "inputSchema": {
                    "type": "object",
                    "properties": {
                        "file": {"type": "string"},
                        "source": {"type": "string"},
                        "preview": {"type": "boolean"},
                    },
                },
            },
            {
                "name": "gui_highlight_part",
                "description": "Highlight named part() occurrences in the live OpenSCAD desktop GUI viewport (or clear=true).",
                "inputSchema": {
                    "type": "object",
                    "properties": {
                        "part_name": {"type": "string"},
                        "clear": {"type": "boolean"},
                    },
                },
            },
            {
                "name": "_app_fetch_scene_chunk",
                "description": "App-only: fetch a base64 chunk of a cached GLB scene.",
                "inputSchema": {
                    "type": "object",
                    "required": ["scene_id", "chunk_index"],
                    "properties": {
                        "scene_id": {"type": "string"},
                        "chunk_index": {"type": "integer"},
                    },
                },
                "_meta": {"ui": {"visibility": ["app"]}},
            },
            {
                "name": "_app_load_model",
                "description": "App-only: load a .scad, .step/.stp, or external CAD file into the 3D viewer.",
                "inputSchema": {
                    "type": "object",
                    "required": ["file"],
                    "properties": {
                        "file": {"type": "string"},
                        "configuration": {"type": "string"},
                        "filter": {"type": "string"},
                    },
                },
                "_meta": {"ui": {"visibility": ["app"]}},
            },
            {
                "name": "_app_sync_live_gui",
                "description": "App-only: sync camera/selection state with the live OpenSCAD desktop GUI.",
                "inputSchema": {
                    "type": "object",
                    "required": ["action"],
                    "properties": {
                        "action": {"type": "string"},
                        "camera": {"type": "object"},
                        "part_name": {"type": "string"},
                        "t": {"type": "number"},
                    },
                },
                "_meta": {"ui": {"visibility": ["app"]}},
            },
        ]
        return tools

    def _build_scene_for_request(self, args: dict[str, Any]) -> dict[str, Any]:
        file_path = str(args.get("file", "") or "").strip()
        source = str(args.get("source", "") or "")
        params = args.get("params") or {}
        config = str(args.get("configuration", "") or "")
        flt = str(args.get("filter", "") or "")
        check_collisions = bool(args.get("check_collisions", True))

        live_status = _call_live_gui("get_gui_session", {}, timeout_s=0.6)
        live_gui_info = {
            "running": bool(live_status.get("ok")),
            "port": live_status.get("port", DEFAULT_GUI_MCP_PORT),
            "active_file": live_status.get("active_file", ""),
        }

        if not file_path and not source:
            active = str(live_status.get("active_file", "") or "").strip()
            if live_status.get("ok") and active and Path(active).is_file():
                file_path = active
            else:
                glb, meta = _build_demo_scene()
                sid, chunk_count = self._store_scene(glb)
                meta.update({
                    "ok": True,
                    "scene_id": sid,
                    "chunk_count": chunk_count,
                    "glb_bytes": len(glb),
                    "live_gui": live_gui_info,
                })
                return meta

        if file_path:
            src_path = Path(file_path)
            if not src_path.is_file():
                return {"ok": False, "error": f"File not found: {file_path}"}
            ext = src_path.suffix.lower()

            # Route external CAD formats to optional external_cad_bridge
            if ext in _EXT_EXTS and EXT_BRIDGE is not None:
                with tempfile.TemporaryDirectory(prefix="openscad_viewer_") as td:
                    glb_path = Path(td) / f"{src_path.stem}.glb"
                    exp = EXT_BRIDGE.export_glb(str(src_path), str(glb_path), configuration=config, filter_str=flt)
                    if not exp.get("ok") or not glb_path.is_file():
                        return {"ok": False, "error": exp.get("error", "External CAD GLB export failed")}
                    glb_bytes = glb_path.read_bytes()
                    sid, chunk_count = self._store_scene(glb_bytes)
                    return {
                        "ok": True,
                        "title": src_path.name,
                        "subtitle": f"External CAD ({config or 'active config'})",
                        "file": str(src_path),
                        "scene_id": sid,
                        "chunk_count": chunk_count,
                        "glb_bytes": len(glb_bytes),
                        "parts": exp.get("parts", []),
                        "collisions": [],
                        "live_gui": live_gui_info,
                    }

            if ext in (".step", ".stp"):
                escaped = str(src_path).replace("\\", "/")
                source = f'import("{escaped}");\n'
                file_path = ""

        # Evaluate .scad (file or inline source) through child openscad --mcp
        base_args: dict[str, Any] = {}
        if file_path:
            base_args["file"] = file_path
        else:
            base_args["source"] = source
        if params:
            base_args["params"] = params

        with tempfile.TemporaryDirectory(prefix="openscad_viewer_") as td:
            out_dir = Path(td)
            bom = self._call_child_tool("generate_bom", base_args)
            parts_meta_by_name: dict[str, dict[str, Any]] = {}
            total_mass_g = 0.0
            if bom.get("ok", True):
                total_mass_g = float(bom.get("total_mass_g", 0.0) or 0.0)
                for row in bom.get("items") or bom.get("bom") or []:
                    nm = str(row.get("part_name") or row.get("name") or "")
                    if nm:
                        parts_meta_by_name[nm.lower()] = row

            exp_res = self._call_child_tool("export_parts", {
                **base_args,
                "out_dir": str(out_dir),
                "format": "binstl",
                "space": "world",
                "per_instance": True,
            })
            exported = (exp_res.get("exports") or exp_res.get("exported") or []) if isinstance(exp_res, dict) else []
            stl_items: list[dict[str, Any]] = []
            collisions: list[dict[str, Any]] = []

            if exported:
                if check_collisions and 1 < len(exported) <= 80:
                    coll = self._call_child_tool("check_interference", base_args)
                    if isinstance(coll, dict):
                        collisions = list(coll.get("collisions") or coll.get("interferences") or [])
                colliding_names = set()
                for c in collisions:
                    if c.get("part_a"):
                        colliding_names.add(str(c["part_a"]).lower())
                    if c.get("part_b"):
                        colliding_names.add(str(c["part_b"]).lower())

                for item in exported:
                    p = Path(str(item.get("path", "")))
                    if not p.is_file():
                        continue
                    pname = str(item.get("part_name") or item.get("name") or p.stem)
                    pm = parts_meta_by_name.get(pname.lower(), {})
                    mat = str(item.get("material") or pm.get("material") or "")
                    proc = str(item.get("process") or pm.get("process") or "")
                    mass_g = pm.get("unit_mass_g") if pm else None
                    pos_b, nrm_b, vc, vmin, vmax = _parse_binary_stl(p)
                    if vc == 0:
                        continue
                    rgba, metallic, roughness, is_blend = _material_style(mat, pname)
                    stl_items.append({
                        "name": pname,
                        "pos_bytes": pos_b,
                        "norm_bytes": nrm_b,
                        "vertex_count": vc,
                        "vmin": vmin,
                        "vmax": vmax,
                        "rgba": rgba,
                        "metallic": metallic,
                        "roughness": roughness,
                        "is_blend": is_blend,
                        "extras": {
                            "part_name": pname,
                            "material": mat,
                            "process": proc,
                            "mass_g": mass_g,
                            "colliding": pname.lower() in colliding_names,
                        },
                    })
            else:
                # Fallback: export whole model as a single STL
                single_stl = out_dir / "model.stl"
                em = self._call_child_tool("export_model", {
                    **base_args,
                    "output": str(single_stl),
                    "format": "binstl",
                })
                if not single_stl.is_file():
                    return {"ok": False, "error": em.get("error", "Failed to export STL for 3D viewer")}
                pos_b, nrm_b, vc, vmin, vmax = _parse_binary_stl(single_stl)
                if vc == 0:
                    return {"ok": False, "error": "Model produced zero triangles"}
                rgba, metallic, roughness, is_blend = _material_style("", "model")
                stl_items.append({
                    "name": Path(file_path).stem if file_path else "model",
                    "pos_bytes": pos_b,
                    "norm_bytes": nrm_b,
                    "vertex_count": vc,
                    "vmin": vmin,
                    "vmax": vmax,
                    "rgba": rgba,
                    "metallic": metallic,
                    "roughness": roughness,
                    "is_blend": is_blend,
                    "extras": {"part_name": Path(file_path).stem if file_path else "model"},
                })

            if not stl_items:
                return {"ok": False, "error": "No renderable 3D triangles produced"}

            glb_bytes = _pack_glb(stl_items)
            sid, chunk_count = self._store_scene(glb_bytes)
            title = Path(file_path).name if file_path else "Inline OpenSCAD Model"
            return {
                "ok": True,
                "title": title,
                "subtitle": f"{len(stl_items)} part{'s' if len(stl_items) != 1 else ''}",
                "file": file_path,
                "scene_id": sid,
                "chunk_count": chunk_count,
                "glb_bytes": len(glb_bytes),
                "total_mass_g": total_mass_g,
                "parts": [it["extras"] | {"name": it["name"], "qty": 1} for it in stl_items],
                "collisions": collisions,
                "live_gui": live_gui_info,
            }

    def _handle_convert_cad(self, args: dict[str, Any]) -> dict[str, Any]:
        file_path = str(args.get("file", "") or "").strip()
        if not file_path:
            return {"ok": False, "error": "file is required"}
        src = Path(file_path)
        ext = src.suffix.lower()
        if ext in _EXT_EXTS and EXT_BRIDGE is not None:
            return EXT_BRIDGE.convert_to_scad(args)
        if ext in (".step", ".stp"):
            insp = self._call_child_tool("inspect_cad_file", {"file": str(src), "compute_geometry": True})
            output = str(args.get("output") or (Path(args.get("out_dir") or src.parent) / f"{src.stem}.scad"))
            out_path = Path(output)
            out_path.parent.mkdir(parents=True, exist_ok=True)
            escaped = str(src).replace("\\", "/")
            scad = (
                f"// Generated wrapper for STEP file: {src.name}\n"
                f"part(\"{src.stem}\", process=\"cots\")\n"
                f"  import(\"{escaped}\");\n"
            )
            out_path.write_text(scad, encoding="utf-8")
            return {"ok": True, "output": str(out_path), "mode": "import_wrapper", "inspection": insp}
        return {"ok": False, "error": f"Unsupported CAD extension '{ext}' (no external bridge loaded for it)"}

    def handle_request(self, req: dict[str, Any]) -> dict[str, Any] | None:
        has_id = "id" in req
        rid = req.get("id")
        method = req.get("method", "")
        params = req.get("params") or {}

        if method.startswith("notifications/"):
            try:
                proc = self._ensure_child()
                if proc.stdin is not None:
                    proc.stdin.write(json.dumps(req) + "\n")
                    proc.stdin.flush()
            except Exception:
                pass
            return None

        if method == "initialize":
            child_resp = self._call_child("initialize", params)
            res = child_resp.get("result", {})
            caps = dict(res.get("capabilities") or {})
            caps.setdefault("tools", {})
            caps["resources"] = {}
            res["capabilities"] = caps
            res["serverInfo"] = {"name": "openscad_frc_mcp", "version": "1.3.0"}
            res["instructions"] = (
                "OpenSCAD FRC MCP rules: Prefer these MCP tools over repeated `openscad` CLI calls. "
                "Model in millimeters (`frc_in()`/`frc_ft()` for imperial) and reuse bundled COTS "
                "parts via `include <frc/all.scad>`. Wrap physical parts and COTS hardware in "
                "`part(name, material=..., process=..., thickness=..., infill=..., mass_g=..., "
                "vendor=...)`. Verify `is_manifold == true`, `degenerate_triangles == 0`, and "
                "`grounded == true` (for 3D prints) with `inspect_geometry` before export. Run "
                "`check_interference`, `check_frame_perimeter`, and `generate_bom` before finalizing "
                "assemblies. Use `export_cnc_plates` (not manual `projection()`) for `process=\"cnc\"` "
                "layered DXF/SVG outputs. Visually inspect `render_views` (`preview`/`studio`) or "
                "`render_cinema` (Blender Cycles) PNGs before presenting designs. Use `open_3d_viewer` "
                "for interactive inspection and `gui_*` tools to sync with the live desktop GUI "
                "(127.0.0.1:27183/mcp)."
            )
            return {"jsonrpc": "2.0", "id": rid, "result": res}

        if method == "ping":
            return {"jsonrpc": "2.0", "id": rid, "result": {}}

        if method == "resources/list":
            resources = [{
                "uri": VIEWER_RESOURCE_URI,
                "name": "OpenSCAD 3D Viewer",
                "description": "Interactive Three.js 3D CAD viewer with glass shading, explode, section cuts, BOM, and live GUI sync.",
                "mimeType": VIEWER_MIME_TYPE,
            }]
            return {"jsonrpc": "2.0", "id": rid, "result": {"resources": resources}}

        if method == "resources/read":
            uri = str(params.get("uri", ""))
            if uri != VIEWER_RESOURCE_URI:
                return {
                    "jsonrpc": "2.0",
                    "id": rid,
                    "error": {"code": -32002, "message": f"Unknown resource URI: {uri}"},
                }
            if not self._viewer_html_path.is_file():
                return {
                    "jsonrpc": "2.0",
                    "id": rid,
                    "error": {"code": -32002, "message": f"Missing viewer asset: {self._viewer_html_path}"},
                }
            html = self._viewer_html_path.read_text(encoding="utf-8")
            return {
                "jsonrpc": "2.0",
                "id": rid,
                "result": {
                    "contents": [{
                        "uri": VIEWER_RESOURCE_URI,
                        "mimeType": VIEWER_MIME_TYPE,
                        "text": html,
                        "_meta": {"ui": {"prefersBorder": False}},
                    }]
                },
            }

        if method == "tools/list":
            child_resp = self._call_child("tools/list", params)
            child_tools = list((child_resp.get("result") or {}).get("tools") or [])
            custom = self._custom_tools()
            custom_names = {t["name"] for t in custom}
            merged = [t for t in child_tools if t.get("name") not in custom_names] + custom
            return {"jsonrpc": "2.0", "id": rid, "result": {"tools": merged}}

        if method == "tools/call":
            tname = str(params.get("name", ""))
            targs = params.get("arguments") or {}

            if tname == "open_3d_viewer" or tname == "_app_load_model":
                payload = self._build_scene_for_request(targs)
                return {"jsonrpc": "2.0", "id": rid, "result": _json_result(payload, not payload.get("ok", False))}

            if tname == "_app_fetch_scene_chunk":
                sid = str(targs.get("scene_id", ""))
                idx = int(targs.get("chunk_index", 0))
                raw = self._scenes.get(sid)
                if raw is None:
                    return {"jsonrpc": "2.0", "id": rid, "result": _json_result({"ok": False, "error": f"Unknown scene_id {sid}"}, True)}
                start = idx * CHUNK_RAW_BYTES
                if start < 0 or start >= len(raw):
                    return {"jsonrpc": "2.0", "id": rid, "result": _json_result({"ok": False, "error": f"Invalid chunk_index {idx}"}, True)}
                b64 = base64.b64encode(raw[start : start + CHUNK_RAW_BYTES]).decode("ascii")
                return {"jsonrpc": "2.0", "id": rid, "result": _json_result({"ok": True, "scene_id": sid, "chunk_index": idx, "data_b64": b64})}

            if tname == "_app_sync_live_gui":
                action = str(targs.get("action", "status"))
                if action == "status":
                    sess = _call_live_gui("get_gui_session", {}, timeout_s=2.0)
                    out = {"ok": bool(sess.get("ok")), "port": sess.get("port", DEFAULT_GUI_MCP_PORT), "session": sess, "error": sess.get("error", "")}
                elif action == "push_camera":
                    out = _call_live_gui("set_gui_camera", targs.get("camera") or {})
                elif action == "highlight_part":
                    out = _call_live_gui("highlight_gui_part", {"part_name": str(targs.get("part_name", ""))})
                elif action == "clear_highlight":
                    out = _call_live_gui("highlight_gui_part", {"clear": True})
                elif action == "set_t":
                    out = _call_live_gui("set_gui_animation_time", {"t": float(targs.get("t", 0.0))})
                else:
                    out = {"ok": False, "error": f"Unknown sync action: {action}"}
                return {"jsonrpc": "2.0", "id": rid, "result": _json_result(out, not out.get("ok", False))}

            if tname == "convert_cad_to_scad":
                payload = self._handle_convert_cad(targs)
                return {"jsonrpc": "2.0", "id": rid, "result": _json_result(payload, not payload.get("ok", False))}

            if tname == "inspect_cad_file":
                fpath = str(targs.get("file", "") or "").strip()
                ext = Path(fpath).suffix.lower() if fpath else ""
                if ext in _EXT_EXTS and EXT_BRIDGE is not None:
                    payload = EXT_BRIDGE.inspect_cad(
                        fpath,
                        filter_str=str(targs.get("filter", "") or ""),
                        configuration=str(targs.get("configuration", "") or ""),
                        compute_geometry=bool(targs.get("compute_geometry", True)),
                    )
                    return {"jsonrpc": "2.0", "id": rid, "result": _json_result(payload, not payload.get("ok", False))}

            if tname == "render_cinema":
                cinema_mod_path = Path(__file__).resolve().parent / "cinema_cycles_renderer.py"
                if not cinema_mod_path.is_file():
                    return {"jsonrpc": "2.0", "id": rid, "result": _json_result({"ok": False, "error": "cinema_cycles_renderer.py missing"}, True)}
                import importlib.util as _ilu
                _spec = _ilu.spec_from_file_location("cinema_cycles_renderer", str(cinema_mod_path))
                assert _spec and _spec.loader
                _mod = _ilu.module_from_spec(_spec)
                _spec.loader.exec_module(_mod)
                payload = _mod.render_cinema(
                    scad_path=str(targs.get("scad", "")),
                    views=list(targs.get("views") or []),
                    params=targs.get("params") or None,
                    decals=targs.get("decals") or None,
                )
                return {"jsonrpc": "2.0", "id": rid, "result": _json_result(payload, not payload.get("ok", False))}

            gui_tool_map = {
                "gui_get_session": "get_gui_session",
                "gui_capture_viewport": "capture_gui_viewport",
                "gui_set_camera": "set_gui_camera",
                "gui_set_animation_time": "set_gui_animation_time",
                "gui_apply_source": "apply_gui_source",
                "gui_highlight_part": "highlight_gui_part",
            }
            if tname in gui_tool_map:
                out = _call_live_gui(gui_tool_map[tname], targs)
                return {"jsonrpc": "2.0", "id": rid, "result": _json_result(out, not out.get("ok", False))}

            return self._call_child("tools/call", params)

        if not has_id:
            return None
        return self._call_child(method, params)

    def close(self) -> None:
        if self._child is not None and self._child.poll() is None:
            try:
                if self._child.stdin:
                    self._child.stdin.close()
                self._child.terminate()
                self._child.wait(timeout=2)
            except Exception:
                try:
                    self._child.kill()
                except Exception:
                    pass


def _is_loopback_host(host_header: str, port: int) -> bool:
    h = host_header.strip().lower()
    if not h:
        return False
    return h in {
        "127.0.0.1",
        "localhost",
        "[::1]",
        f"127.0.0.1:{port}",
        f"localhost:{port}",
        f"[::1]:{port}",
    }


def _is_loopback_origin(origin_header: str) -> bool:
    orig = origin_header.strip().lower()
    if not orig:
        return True
    return (
        orig.startswith("http://127.0.0.1")
        or orig.startswith("http://localhost")
        or orig.startswith("http://[::1]")
    )


def run_http_server(mux: Multiplexer, port: int, token: str = "") -> int:
    if port != 0 and port in RESERVED_LOCAL_PORTS:
        sys.stderr.write(f"openscad_mcp_launcher error: refusing reserved local port {port}\n")
        return 1

    expected_token = token.strip()

    class McpHttpHandler(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, format: str, *args: Any) -> None:
            sys.stderr.write(f"[openscad_frc_mcp http] {format % args}\n")

        def _send_json(self, code: int, body: dict[str, Any] | None, extra_headers: dict[str, str] | None = None) -> None:
            raw = b"" if body is None else json.dumps(body).encode("utf-8")
            self.send_response(code)
            if body is not None:
                self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(raw)))
            if extra_headers:
                for k, v in extra_headers.items():
                    self.send_header(k, v)
            self.send_header("Connection", "close")
            self.end_headers()
            if raw:
                self.wfile.write(raw)

        def _cors_headers(self) -> dict[str, str]:
            origin = self.headers.get("Origin", "").strip()
            headers = {
                "Access-Control-Allow-Methods": "POST, OPTIONS",
                "Access-Control-Allow-Headers": "Content-Type, Authorization, Mcp-Protocol-Version",
            }
            if origin and _is_loopback_origin(origin):
                headers["Access-Control-Allow-Origin"] = origin
            return headers

        def _authorized(self) -> bool:
            if expected_token:
                auth = self.headers.get("Authorization", "")
                if not auth.startswith("Bearer "):
                    self._send_json(401, {"error": "Missing or invalid Bearer token"})
                    return False
                supplied = auth[7:].strip()
                if not hmac.compare_digest(supplied, expected_token):
                    self._send_json(403, {"error": "Invalid Bearer token"})
                    return False
                return True

            host = self.headers.get("Host", "")
            origin = self.headers.get("Origin", "")
            bound_port = int(self.server.server_address[1])
            if not _is_loopback_host(host, bound_port) or not _is_loopback_origin(origin):
                self._send_json(403, {"error": "Forbidden Host or Origin (loopback only)"})
                return False
            return True

        def _clean_path(self) -> str:
            return self.path.split("?", 1)[0]

        def do_OPTIONS(self) -> None:
            if self._clean_path() != "/mcp":
                self._send_json(404, {"error": "Not found"})
                return
            if not expected_token:
                origin = self.headers.get("Origin", "")
                host = self.headers.get("Host", "")
                bound_port = int(self.server.server_address[1])
                if not _is_loopback_host(host, bound_port) or not _is_loopback_origin(origin):
                    self._send_json(403, {"error": "Forbidden Host or Origin (loopback only)"})
                    return
            self._send_json(204, None, self._cors_headers())

        def do_GET(self) -> None:
            p = self._clean_path()
            if p == "/health":
                if not expected_token:
                    host = self.headers.get("Host", "")
                    origin = self.headers.get("Origin", "")
                    bound_port = int(self.server.server_address[1])
                    if not _is_loopback_host(host, bound_port) or not _is_loopback_origin(origin):
                        self._send_json(403, {"error": "Forbidden Host or Origin (loopback only)"})
                        return
                bound_port = int(self.server.server_address[1])
                self._send_json(200, {
                    "ok": True,
                    "server": "openscad_frc_mcp",
                    "port": bound_port,
                    "auth_required": bool(expected_token),
                })
                return
            if p == "/mcp":
                if not self._authorized():
                    return
                self._send_json(
                    405,
                    {"error": "SSE stream not supported; use POST /mcp"},
                    {"Allow": "POST, OPTIONS", **self._cors_headers()},
                )
                return
            self._send_json(404, {"error": "Not found"})

        def do_POST(self) -> None:
            if self._clean_path() != "/mcp":
                self._send_json(404, {"error": "Not found"})
                return
            if not self._authorized():
                return
            try:
                content_len = int(self.headers.get("Content-Length", "0"))
            except ValueError:
                self._send_json(400, {"error": "Invalid Content-Length"})
                return
            if content_len < 0 or content_len > 16 * 1024 * 1024:
                self._send_json(413, {"error": "Request exceeds 16 MiB limit"})
                return
            raw_body = self.rfile.read(content_len)
            try:
                req = json.loads(raw_body.decode("utf-8"))
            except Exception as exc:
                self._send_json(400, {
                    "jsonrpc": "2.0",
                    "id": None,
                    "error": {"code": -32700, "message": f"Parse error: {exc}"},
                }, self._cors_headers())
                return
            try:
                resp = mux.handle_request(req)
            except Exception as exc:
                resp = {
                    "jsonrpc": "2.0",
                    "id": req.get("id") if isinstance(req, dict) else None,
                    "error": {"code": -32603, "message": str(exc)},
                }
            if resp is None:
                self._send_json(202, None, self._cors_headers())
                return
            self._send_json(200, resp, self._cors_headers())

    httpd = ThreadingHTTPServer(("127.0.0.1", port), McpHttpHandler)
    actual_port = int(httpd.server_address[1])
    mode_note = "Bearer token auth enabled" if expected_token else "loopback-only Host/Origin"
    sys.stderr.write(
        f"openscad_frc_mcp HTTP listening on http://127.0.0.1:{actual_port}/mcp ({mode_note})\n"
    )
    sys.stderr.flush()
    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        httpd.server_close()
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(add_help=False)
    parser.add_argument("--http", action="store_true")
    parser.add_argument("--http-port", "--port", dest="http_port", type=int, default=DEFAULT_HTTP_MCP_PORT)
    parser.add_argument("--http-token", default="")
    ns, forwarded_args = parser.parse_known_args(sys.argv[1:])

    try:
        binary = find_openscad_binary()
    except FileNotFoundError as exc:
        sys.stderr.write(f"openscad_mcp_launcher error: {exc}\n")
        return 1

    env = os.environ.copy()
    if sys.platform == "win32":
        bin_dir = Path(binary).resolve().parent
        _prepend_path(env, str(bin_dir))
        if not env.get("QT_QPA_PLATFORM_PLUGIN_PATH"):
            for qt_plugins in (bin_dir / "plugins", bin_dir):
                if (qt_plugins / "platforms" / "qwindows.dll").is_file():
                    env["QT_QPA_PLATFORM_PLUGIN_PATH"] = str(qt_plugins)
                    break
        msys_bin = r"C:\msys64\ucrt64\bin"
        if Path(msys_bin).is_dir():
            _prepend_path(env, msys_bin)
        _prepend_path(env, str(bin_dir))

    mux = Multiplexer([binary, "--mcp", *forwarded_args], env)
    try:
        if ns.http:
            return run_http_server(mux, ns.http_port, ns.http_token)
        for line in sys.stdin:
            line = line.strip()
            if not line:
                continue
            try:
                req = json.loads(line)
            except json.JSONDecodeError as exc:
                err = {
                    "jsonrpc": "2.0",
                    "id": None,
                    "error": {"code": -32700, "message": f"Parse error: {exc}"},
                }
                sys.stdout.write(json.dumps(err) + "\n")
                sys.stdout.flush()
                continue
            try:
                resp = mux.handle_request(req)
            except Exception as exc:
                resp = {
                    "jsonrpc": "2.0",
                    "id": req.get("id"),
                    "error": {"code": -32603, "message": str(exc)},
                }
            if resp is not None:
                sys.stdout.write(json.dumps(resp) + "\n")
                sys.stdout.flush()
    finally:
        mux.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
