#!/usr/bin/env python3
"""Headless Blender Cycles (RTX OptiX) cinema path-tracer for OpenSCAD FRC assemblies.

Runs in two modes:
  1. Host CLI / library mode: exports cached Manifold+lazy-union .3mf via openscad.exe,
     launches one headless Blender Cycles session for all requested views, and optionally
     alpha-crops transparent renders.
  2. Blender worker mode (`blender --background --factory-startup --python cinema_cycles_renderer.py -- --job <job.json>`):
     builds physically based Cycles materials (refractive Lexan IOR 1.586 + Volume Absorption,
     1000D Cordura bumper weave, brushed 6061-T6, bead-blasted black anodize with Bevel node,
     satin nylon Winner Banner, green PU Stealth wheels), sets exact OpenSCAD camera math,
     and path-traces via OptiX GPU with AgX tone mapping.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import time
from typing import Any
import xml.etree.ElementTree as ET
import zipfile


def _is_inside_blender() -> bool:
    try:
        import bpy  # noqa: F401
        return True
    except ImportError:
        return False


# ============================================================================
# Host-side helpers (OpenSCAD .3mf export + Blender discovery + CLI launcher)
# ============================================================================

def find_blender_exe() -> Path | None:
    env_p = os.environ.get("BLENDER_EXE", "").strip()
    if env_p and Path(env_p).is_file():
        return Path(env_p)
    found = shutil.which("blender")
    if found:
        return Path(found)
    for fixed in (
        Path(r"C:\Users\dalet\tools\blender-5.3.1\Blender Foundation\Blender 5.3\blender.exe"),
    ):
        if fixed.is_file():
            return fixed
    for root_dir in (
        Path(r"C:\Program Files\Blender Foundation"),
        Path(r"C:\Users\dalet\tools"),
    ):
        if root_dir.is_dir():
            candidates = sorted(root_dir.rglob("blender.exe"), reverse=True)
            if candidates:
                return candidates[0]
    return None


def find_openscad_exe() -> Path | None:
    for p in (
        os.environ.get("OPENSCAD_EXE", "").strip(),
        r"C:\Users\dalet\builds\openscad-ucrt64\openscad.exe",
        shutil.which("openscad") or "",
    ):
        if p and Path(p).is_file():
            return Path(p)
    return None


def export_cached_3mf(
    scad_path: Path,
    params: dict[str, Any] | None = None,
    cache_dir: Path | None = None,
    openscad_exe: Path | None = None,
) -> Path:
    scad_path = scad_path.resolve()
    if not scad_path.is_file():
        raise FileNotFoundError(f"SCAD file not found: {scad_path}")
    exe = openscad_exe or find_openscad_exe()
    if exe is None:
        raise FileNotFoundError("openscad.exe not found")

    st = scad_path.stat()
    params_json = json.dumps(params or {}, sort_keys=True, separators=(",", ":"))
    key_src = f"{scad_path}|{st.st_mtime_ns}|{st.st_size}|{params_json}"
    key = hashlib.sha256(key_src.encode("utf-8")).hexdigest()[:16]

    cdir = cache_dir or (Path(tempfile.gettempdir()) / "openscad_cinema_cache")
    cdir.mkdir(parents=True, exist_ok=True)
    out_3mf = cdir / f"{scad_path.stem}_{key}.3mf"
    if out_3mf.is_file() and out_3mf.stat().st_size > 1024:
        return out_3mf

    env = os.environ.copy()
    env["PATH"] = f"{r'C:\msys64\ucrt64\bin'};{exe.parent};{env.get('PATH', '')}"

    args = [
        str(exe),
        "--backend=Manifold",
        "--enable=lazy-union",
        "--enable=part",
    ]
    if params:
        args.append(f"--params-json={params_json}")
    args.extend(["-o", str(out_3mf), str(scad_path)])

    proc = subprocess.run(
        args,
        env=env,
        capture_output=True,
        text=True,
        timeout=300,
        check=False,
    )
    if proc.returncode != 0 or not out_3mf.is_file() or out_3mf.stat().st_size == 0:
        raise RuntimeError(
            f"OpenSCAD 3MF export failed (rc={proc.returncode}): {proc.stderr[-1200:]}"
        )
    return out_3mf


def _crop_alpha_file(path: Path, thresh: int, pad_frac: float) -> tuple[int, int] | None:
    try:
        from PIL import Image
    except ImportError:
        py3 = Path(r"C:\msys64\ucrt64\bin\python3.exe")
        if py3.is_file():
            code = (
                "import sys; from PIL import Image; "
                "p=sys.argv[1]; th=int(sys.argv[2]); pf=float(sys.argv[3]); "
                "im=Image.open(p).convert('RGBA'); "
                "bb=im.getchannel('A').point(lambda x:255 if x>th else 0).getbbox(); "
                "sys.exit(0) if not bb else None; "
                "x0,y0,x1,y1=bb; w,h=im.size; pad=int(round(max(x1-x0,y1-y0)*pf)); "
                "cr=im.crop((max(0,x0-pad),max(0,y0-pad),min(w,x1+pad),min(h,y1+pad))); "
                "cr.save(p); print(f'{cr.size[0]}x{cr.size[1]}')"
            )
            r = subprocess.run([str(py3), "-c", code, str(path), str(thresh), str(pad_frac)], capture_output=True, text=True, check=False)
            if r.returncode == 0 and "x" in r.stdout:
                parts = r.stdout.strip().split("x")
                return int(parts[0]), int(parts[1])
        return None

    im = Image.open(path).convert("RGBA")
    bb = im.getchannel("A").point(lambda x: 255 if x > thresh else 0).getbbox()
    if bb is None:
        return im.size
    x0, y0, x1, y1 = bb
    w, h = im.size
    pad = int(round(max(x1 - x0, y1 - y0) * pad_frac))
    cr = im.crop((max(0, x0 - pad), max(0, y0 - pad), min(w, x1 + pad), min(h, y1 + pad)))
    cr.save(path)
    return cr.size


def render_cinema(
    scad_path: str | Path,
    views: list[dict[str, Any]],
    params: dict[str, Any] | None = None,
    cache_dir: str | Path | None = None,
    blender_exe: str | Path | None = None,
    openscad_exe: str | Path | None = None,
    timeout_s: int = 900,
) -> dict[str, Any]:
    t0 = time.monotonic()
    b_exe = Path(blender_exe) if blender_exe else find_blender_exe()
    if b_exe is None or not b_exe.is_file():
        return {"ok": False, "error": "Blender executable not found (install BlenderFoundation.Blender or set BLENDER_EXE)"}

    s_path = Path(scad_path)
    c_dir = Path(cache_dir) if cache_dir else None
    o_exe = Path(openscad_exe) if openscad_exe else None

    try:
        mesh_3mf = export_cached_3mf(s_path, params=params, cache_dir=c_dir, openscad_exe=o_exe)
    except Exception as exc:
        return {"ok": False, "error": str(exc)}

    for v in views:
        out_p = Path(str(v["output"])).resolve()
        out_p.parent.mkdir(parents=True, exist_ok=True)
        v["output"] = str(out_p)

    with tempfile.TemporaryDirectory(prefix="openscad_cycles_") as td:
        job_path = Path(td) / "job.json"
        result_path = Path(td) / "result.json"
        job = {
            "mesh_3mf": str(mesh_3mf),
            "views": views,
            "result_path": str(result_path),
        }
        job_path.write_text(json.dumps(job, indent=2), encoding="utf-8")

        cmd = [
            str(b_exe),
            "--background",
            "--factory-startup",
            "--python-exit-code",
            "1",
            "--python",
            str(Path(__file__).resolve()),
            "--",
            "--job",
            str(job_path),
        ]
        proc = subprocess.run(
            cmd,
            capture_output=True,
            text=True,
            timeout=timeout_s,
            check=False,
        )
        if proc.returncode != 0 or not result_path.is_file():
            tail = ((proc.stdout or "") + "\n" + (proc.stderr or ""))[-2000:]
            return {"ok": False, "error": f"Blender Cycles failed (rc={proc.returncode}): {tail}"}

        res = json.loads(result_path.read_text(encoding="utf-8"))

    # Optional host-side alpha crop for transparent views
    for v in views:
        if v.get("backdrop") == "transparent" and v.get("crop_alpha"):
            out_p = Path(v["output"])
            if out_p.is_file():
                cropped = _crop_alpha_file(
                    out_p,
                    int(v.get("alpha_thresh", 4)),
                    float(v.get("pad_frac", 0.035)),
                )
                if cropped:
                    for item in res.get("outputs", []):
                        if item.get("output") == str(out_p):
                            item["cropped_size"] = list(cropped)

    res["ok"] = True
    res["mesh_3mf"] = str(mesh_3mf)
    res["total_elapsed_s"] = round(time.monotonic() - t0, 2)
    return res


# ============================================================================
# Blender 5.x Cycles OptiX worker
# ============================================================================

def _srgb_to_linear(c: float) -> float:
    c = max(0.0, min(1.0, c))
    if c <= 0.04045:
        return c / 12.92
    return ((c + 0.055) / 1.055) ** 2.4


def _hex_to_rgba_linear(hex_str: str) -> tuple[float, float, float, float]:
    h = hex_str.strip().lstrip("#")
    if len(h) == 6:
        h += "FF"
    r = int(h[0:2], 16) / 255.0
    g = int(h[2:4], 16) / 255.0
    b = int(h[4:6], 16) / 255.0
    a = int(h[6:8], 16) / 255.0
    return (_srgb_to_linear(r), _srgb_to_linear(g), _srgb_to_linear(b), a)


def _set_input(node: Any, name: str, value: Any) -> bool:
    sock = node.inputs.get(name)
    if sock is not None:
        sock.default_value = value
        return True
    return False


def _local_tag(tag: str) -> str:
    return tag.rsplit("}", 1)[-1] if "}" in tag else tag


def _parse_3mf_groups(mesh_3mf: Path) -> tuple[dict[str, tuple[list[tuple[float, float, float]], list[tuple[int, int, int]]]], tuple[float, float, float], tuple[float, float, float]]:
    """Parse 3MF triangles grouped by material key (e.g. '#C00000FF#fabric' vs '#0F4BCBFF')."""
    import numpy as np

    with zipfile.ZipFile(mesh_3mf, "r") as zf:
        model_xml = zf.read("3D/3dmodel.model")
    root = ET.fromstring(model_xml)

    # Collect resource color/material maps
    color_maps: dict[str, list[str]] = {}
    for elem in root.iter():
        lt = _local_tag(elem.tag)
        if lt == "colorgroup":
            gid = elem.attrib.get("id", "")
            cols = [ch.attrib.get("color", "#CCCCCCFF").upper() for ch in elem if _local_tag(ch.tag) == "color"]
            color_maps[gid] = cols
        elif lt == "basematerials":
            gid = elem.attrib.get("id", "")
            cols = [ch.attrib.get("displaycolor", "#CCCCCCFF").upper() for ch in elem if _local_tag(ch.tag) == "base"]
            color_maps[gid] = cols

    # Parse mesh objects
    objects: dict[str, dict[str, Any]] = {}
    for elem in root.iter():
        if _local_tag(elem.tag) == "object" and "id" in elem.attrib:
            oid = elem.attrib["id"]
            default_pid = elem.attrib.get("pid", "")
            default_pindex = int(elem.attrib.get("pindex", "0") or "0")
            mesh_el = next((c for c in elem if _local_tag(c.tag) == "mesh"), None)
            if mesh_el is None:
                continue
            verts_el = next((c for c in mesh_el if _local_tag(c.tag) == "vertices"), None)
            tris_el = next((c for c in mesh_el if _local_tag(c.tag) == "triangles"), None)
            if verts_el is None or tris_el is None:
                continue
            verts = [
                (
                    float(v.attrib["x"]) * 0.001,
                    float(v.attrib["y"]) * 0.001,
                    float(v.attrib["z"]) * 0.001,
                )
                for v in verts_el
                if _local_tag(v.tag) == "vertex"
            ]
            tris_raw = []
            for t in tris_el:
                if _local_tag(t.tag) != "triangle":
                    continue
                v1 = int(t.attrib["v1"])
                v2 = int(t.attrib["v2"])
                v3 = int(t.attrib["v3"])
                pid = t.attrib.get("pid", default_pid)
                p1 = int(t.attrib.get("p1", str(default_pindex)) or "0")
                col_hex = "#CCCCCCFF"
                if pid in color_maps and 0 <= p1 < len(color_maps[pid]):
                    col_hex = color_maps[pid][p1]
                tris_raw.append((v1, v2, v3, col_hex))
            objects[oid] = {"verts": verts, "tris": tris_raw}

    # Build item transforms (fallback to identity all objects if no build items)
    def parse_xform(s: str | None) -> Any:
        m = np.eye(4, dtype=np.float64)
        if not s:
            return m
        vals = [float(x) for x in s.split()]
        if len(vals) == 12:
            m[0, 0], m[1, 0], m[2, 0] = vals[0], vals[1], vals[2]
            m[0, 1], m[1, 1], m[2, 1] = vals[3], vals[4], vals[5]
            m[0, 2], m[1, 2], m[2, 2] = vals[6], vals[7], vals[8]
            m[0, 3], m[1, 3], m[2, 3] = vals[9] * 0.001, vals[10] * 0.001, vals[11] * 0.001
        return m

    build_items = []
    for elem in root.iter():
        if _local_tag(elem.tag) == "build":
            for it in elem:
                if _local_tag(it.tag) == "item" and it.attrib.get("objectid") in objects:
                    build_items.append((it.attrib["objectid"], parse_xform(it.attrib.get("transform"))))
    if not build_items:
        build_items = [(oid, np.eye(4, dtype=np.float64)) for oid in objects]

    # Group triangles by material key (splitting low-Z crimson into Cordura bumper fabric vs elevated anodized red)
    grouped_verts: dict[str, list[np.ndarray]] = {}
    grouped_faces: dict[str, list[np.ndarray]] = {}
    grouped_offsets: dict[str, int] = {}

    vmin = np.array([1e9, 1e9, 1e9], dtype=np.float64)
    vmax = np.array([-1e9, -1e9, -1e9], dtype=np.float64)

    for oid, xform in build_items:
        obj = objects[oid]
        v_arr = np.asarray(obj["verts"], dtype=np.float64)
        if len(v_arr) == 0 or not obj["tris"]:
            continue
        if not np.allclose(xform, np.eye(4)):
            v_arr = (v_arr @ xform[:3, :3].T) + xform[:3, 3]
        vmin = np.minimum(vmin, v_arr.min(axis=0))
        vmax = np.maximum(vmax, v_arr.max(axis=0))

        # Bucket triangles by hex first
        by_hex: dict[str, list[tuple[int, int, int]]] = {}
        for v1, v2, v3, col_hex in obj["tris"]:
            by_hex.setdefault(col_hex, []).append((v1, v2, v3))

        for col_hex, f_list in by_hex.items():
            f_arr = np.asarray(f_list, dtype=np.int32)
            # Split crimson/red at low Z (bumper zone z <= 0.175 m) into Cordura fabric vs anodized metal
            h = col_hex.lstrip("#")
            r = int(h[0:2], 16) / 255.0
            g = int(h[2:4], 16) / 255.0
            b = int(h[4:6], 16) / 255.0
            a = (int(h[6:8], 16) / 255.0) if len(h) >= 8 else 1.0
            if a > 0.95 and r > 0.55 and g < 0.15 and b < 0.15:
                cz = v_arr[f_arr, 2].mean(axis=1)
                low_mask = cz <= 0.175
                buckets = [
                    (f"{col_hex}#cordura", f_arr[low_mask]),
                    (col_hex, f_arr[~low_mask]),
                ]
            else:
                buckets = [(col_hex, f_arr)]

            for mat_key, sub_f in buckets:
                if len(sub_f) == 0:
                    continue
                used_idx, inv_idx = np.unique(sub_f.ravel(), return_inverse=True)
                local_v = v_arr[used_idx].astype(np.float32)
                local_f = inv_idx.reshape(-1, 3).astype(np.int32)
                off = grouped_offsets.get(mat_key, 0)
                grouped_verts.setdefault(mat_key, []).append(local_v)
                grouped_faces.setdefault(mat_key, []).append(local_f + off)
                grouped_offsets[mat_key] = off + len(local_v)

    result: dict[str, tuple[Any, Any]] = {}
    for mk in grouped_verts:
        result[mk] = (np.vstack(grouped_verts[mk]), np.vstack(grouped_faces[mk]))
    return result, tuple(vmin.tolist()), tuple(vmax.tolist())


def _compute_crease_normals(verts: Any, faces: Any, crease_deg: float = 35.0) -> Any:
    """Fast vectorized crease-angle split corner normals (smooth curved drums, crisp CNC plates)."""
    import numpy as np

    n_verts = len(verts)
    n_faces = len(faces)
    v0 = verts[faces[:, 0]].astype(np.float64)
    v1 = verts[faces[:, 1]].astype(np.float64)
    v2 = verts[faces[:, 2]].astype(np.float64)
    fn_raw = np.cross(v1 - v0, v2 - v0)
    flens = np.linalg.norm(fn_raw, axis=1, keepdims=True)
    fn = np.where(flens > 1e-12, fn_raw / np.maximum(flens, 1e-12), np.array([0.0, 0.0, 1.0]))

    # Vertex-accumulated average normal (area-weighted via raw cross product)
    vn = np.zeros((n_verts, 3), dtype=np.float64)
    np.add.at(vn, faces[:, 0], fn_raw)
    np.add.at(vn, faces[:, 1], fn_raw)
    np.add.at(vn, faces[:, 2], fn_raw)
    vlens = np.linalg.norm(vn, axis=1, keepdims=True)
    vn = np.where(vlens > 1e-12, vn / np.maximum(vlens, 1e-12), np.array([0.0, 0.0, 1.0]))

    cos_thresh = math.cos(math.radians(crease_deg))
    corner_fn = np.repeat(fn, 3, axis=0)
    corner_vn = vn[faces.ravel()]
    dots = np.einsum("ij,ij->i", corner_fn, corner_vn)
    use_smooth = dots >= cos_thresh
    out_n = np.where(use_smooth[:, None], corner_vn, corner_fn)
    nl = np.linalg.norm(out_n, axis=1, keepdims=True)
    out_n = np.where(nl > 1e-12, out_n / np.maximum(nl, 1e-12), corner_fn)
    return out_n.astype(np.float32)


def _build_cycles_material(mat_key: str) -> Any:
    import bpy

    is_cordura = mat_key.endswith("#cordura")
    hex_col = mat_key[:-8] if is_cordura else mat_key
    if not hex_col.startswith("#"):
        hex_col = "#" + hex_col
    lin_r, lin_g, lin_b, alpha = _hex_to_rgba_linear(hex_col)

    h = hex_col.lstrip("#")
    sr = int(h[0:2], 16) / 255.0
    sg = int(h[2:4], 16) / 255.0
    sb = int(h[4:6], 16) / 255.0
    lum = 0.299 * sr + 0.587 * sg + 0.114 * sb
    cmax = max(sr, sg, sb)
    cmin = min(sr, sg, sb)
    sat = (cmax - cmin) / max(cmax, 1e-4)

    mat = bpy.data.materials.new(name=f"mat_{mat_key}")
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    out.location = (600, 0)
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.location = (200, 0)
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    # Coordinate node for procedural textures
    tex_coord = nt.nodes.new("ShaderNodeTexCoord")
    tex_coord.location = (-800, -150)

    def attach_bevel(radius_m: float, samples: int = 4) -> None:
        bev = nt.nodes.new("ShaderNodeBevel")
        bev.location = (-100, -320)
        bev.samples = samples
        bev.inputs["Radius"].default_value = radius_m
        nt.links.new(bev.outputs["Normal"], bsdf.inputs["Normal"])

    # 1. Optical Lexan / Polycarbonate (clear glass)
    if alpha < 0.95:
        _set_input(bsdf, "Base Color", (0.94, 0.985, 1.0, 1.0))
        _set_input(bsdf, "Transmission Weight", 1.0)
        _set_input(bsdf, "IOR", 1.586)
        _set_input(bsdf, "Roughness", 0.012)
        _set_input(bsdf, "Specular IOR Level", 0.55)
        _set_input(bsdf, "Coat Weight", 0.25)
        _set_input(bsdf, "Coat Roughness", 0.015)

        vol = nt.nodes.new("ShaderNodeVolumeAbsorption")
        vol.location = (200, -340)
        vol.inputs["Color"].default_value = (0.72, 0.90, 0.99, 1.0)
        vol.inputs["Density"].default_value = 3.2
        nt.links.new(vol.outputs["Volume"], out.inputs["Volume"])
        return mat

    # 2. 1000D Cordura bumper fabric (low-Z crimson)
    if is_cordura:
        _set_input(bsdf, "Base Color", (lin_r * 0.60, lin_g * 0.28, lin_b * 0.28, 1.0))
        _set_input(bsdf, "Metallic", 0.0)
        _set_input(bsdf, "Roughness", 0.72)
        _set_input(bsdf, "Sheen Weight", 0.18)
        _set_input(bsdf, "Sheen Roughness", 0.55)
        _set_input(bsdf, "Sheen Tint", (0.75, 0.06, 0.08, 1.0))
        _set_input(bsdf, "Specular IOR Level", 0.25)

        wave_x = nt.nodes.new("ShaderNodeTexWave")
        wave_x.location = (-550, -120)
        wave_x.wave_type = "BANDS"
        wave_x.bands_direction = "X"
        wave_x.inputs["Scale"].default_value = 260.0
        wave_x.inputs["Distortion"].default_value = 0.8
        wave_y = nt.nodes.new("ShaderNodeTexWave")
        wave_y.location = (-550, -320)
        wave_y.wave_type = "BANDS"
        wave_y.bands_direction = "Z"
        wave_y.inputs["Scale"].default_value = 260.0
        wave_y.inputs["Distortion"].default_value = 0.8
        nt.links.new(tex_coord.outputs["Object"], wave_x.inputs["Vector"])
        nt.links.new(tex_coord.outputs["Object"], wave_y.inputs["Vector"])

        mix_w = nt.nodes.new("ShaderNodeMath")
        mix_w.location = (-320, -220)
        mix_w.operation = "MULTIPLY"
        nt.links.new(wave_x.outputs["Fac"], mix_w.inputs[0])
        nt.links.new(wave_y.outputs["Fac"], mix_w.inputs[1])

        bump = nt.nodes.new("ShaderNodeBump")
        bump.location = (-120, -200)
        bump.inputs["Strength"].default_value = 0.14
        bump.inputs["Distance"].default_value = 0.0005
        nt.links.new(mix_w.outputs["Value"], bump.inputs["Height"])

        bev = nt.nodes.new("ShaderNodeBevel")
        bev.location = (-320, -400)
        bev.samples = 3
        bev.inputs["Radius"].default_value = 0.0018
        nt.links.new(bev.outputs["Normal"], bump.inputs["Normal"])
        nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
        return mat

    # 3. Satin Royal-Blue FIRST Winner Banner (#0F4BCB)
    if sb > 0.55 and sr < 0.22 and sg < 0.45:
        _set_input(bsdf, "Base Color", (lin_r * 0.66, lin_g * 0.70, lin_b * 0.90, 1.0))
        _set_input(bsdf, "Metallic", 0.0)
        _set_input(bsdf, "Roughness", 0.42)
        _set_input(bsdf, "Anisotropic", 0.30)
        _set_input(bsdf, "Sheen Weight", 0.16)
        _set_input(bsdf, "Sheen Roughness", 0.48)
        _set_input(bsdf, "Sheen Tint", (0.20, 0.42, 0.95, 1.0))
        _set_input(bsdf, "Specular IOR Level", 0.30)

        noise = nt.nodes.new("ShaderNodeTexNoise")
        noise.location = (-520, -200)
        noise.inputs["Scale"].default_value = 950.0
        noise.inputs["Detail"].default_value = 4.0
        nt.links.new(tex_coord.outputs["Object"], noise.inputs["Vector"])
        bump = nt.nodes.new("ShaderNodeBump")
        bump.location = (-200, -200)
        bump.inputs["Strength"].default_value = 0.05
        bump.inputs["Distance"].default_value = 0.0003
        nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
        nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
        return mat

    # 4. Bead-blasted black anodize (R23-0303 Twin Happy Faces, black plates)
    if lum < 0.16 and sat < 0.25:
        _set_input(bsdf, "Base Color", (max(lin_r, 0.012), max(lin_g, 0.012), max(lin_b, 0.014), 1.0))
        _set_input(bsdf, "Metallic", 0.78)
        _set_input(bsdf, "Roughness", 0.29)

        noise = nt.nodes.new("ShaderNodeTexNoise")
        noise.location = (-520, -220)
        noise.inputs["Scale"].default_value = 3500.0
        noise.inputs["Detail"].default_value = 6.0
        nt.links.new(tex_coord.outputs["Object"], noise.inputs["Vector"])
        bump = nt.nodes.new("ShaderNodeBump")
        bump.location = (-240, -220)
        bump.inputs["Strength"].default_value = 0.035
        bump.inputs["Distance"].default_value = 0.00015
        nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
        bev = nt.nodes.new("ShaderNodeBevel")
        bev.location = (-460, -400)
        bev.samples = 4
        bev.inputs["Radius"].default_value = 0.00028
        nt.links.new(bev.outputs["Normal"], bump.inputs["Normal"])
        nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
        return mat

    # 5. Green 60A Polyurethane Stealth Wheels
    if sg > 0.55 and sr < 0.30 and sb < 0.30:
        _set_input(bsdf, "Base Color", (lin_r, lin_g * 0.90, lin_b, 1.0))
        _set_input(bsdf, "Metallic", 0.0)
        _set_input(bsdf, "Roughness", 0.36)
        _set_input(bsdf, "Subsurface Weight", 0.18)
        _set_input(bsdf, "Coat Weight", 0.14)
        attach_bevel(0.00035, 3)
        return mat

    # 6. Brushed 6061-T6 aluminum & stainless steel
    if sat < 0.14 and 0.25 <= lum <= 0.92:
        _set_input(bsdf, "Base Color", (lin_r, lin_g, lin_b, 1.0))
        _set_input(bsdf, "Metallic", 0.94)
        _set_input(bsdf, "Roughness", 0.19)
        _set_input(bsdf, "Anisotropic", 0.58)
        mapping = nt.nodes.new("ShaderNodeMapping")
        mapping.location = (-600, -180)
        mapping.inputs["Scale"].default_value = (12.0, 220.0, 220.0)
        nt.links.new(tex_coord.outputs["Object"], mapping.inputs["Vector"])
        noise = nt.nodes.new("ShaderNodeTexNoise")
        noise.location = (-400, -180)
        noise.inputs["Scale"].default_value = 40.0
        noise.inputs["Detail"].default_value = 5.0
        nt.links.new(mapping.outputs["Vector"], noise.inputs["Vector"])
        bump = nt.nodes.new("ShaderNodeBump")
        bump.location = (-200, -180)
        bump.inputs["Strength"].default_value = 0.03
        bump.inputs["Distance"].default_value = 0.00012
        nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
        bev = nt.nodes.new("ShaderNodeBevel")
        bev.location = (-400, -380)
        bev.samples = 3
        bev.inputs["Radius"].default_value = 0.00022
        nt.links.new(bev.outputs["Normal"], bump.inputs["Normal"])
        nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
        return mat

    # 7. White tackle-twill lettering / bright accents
    if lum > 0.92 and sat < 0.10:
        _set_input(bsdf, "Base Color", (0.94, 0.95, 0.97, 1.0))
        _set_input(bsdf, "Metallic", 0.05)
        _set_input(bsdf, "Roughness", 0.30)
        _set_input(bsdf, "Sheen Weight", 0.30)
        attach_bevel(0.00020, 2)
        return mat

    # 8. Anodized crimson aluminum & saturated accents
    _set_input(bsdf, "Base Color", (lin_r, lin_g, lin_b, 1.0))
    _set_input(bsdf, "Metallic", 0.72 if sat > 0.45 else 0.25)
    _set_input(bsdf, "Roughness", 0.24 if sat > 0.45 else 0.38)
    _set_input(bsdf, "Coat Weight", 0.22 if sat > 0.45 else 0.05)
    attach_bevel(0.00025, 3)
    return mat


def _configure_cycles_gpu(scene: Any) -> str:
    import bpy

    scene.render.engine = "CYCLES"
    prefs = bpy.context.preferences.addons["cycles"].preferences
    chosen = "CPU"
    for dev_type in ("OPTIX", "CUDA"):
        try:
            prefs.compute_device_type = dev_type
            prefs.get_devices()
            found_gpu = False
            for d in prefs.devices:
                if d.type == dev_type:
                    d.use = True
                    found_gpu = True
                else:
                    d.use = False
            if found_gpu:
                scene.cycles.device = "GPU"
                chosen = dev_type
                break
        except Exception:
            continue
    if chosen == "CPU":
        scene.cycles.device = "CPU"

    scene.cycles.use_adaptive_sampling = True
    scene.cycles.adaptive_threshold = 0.015
    scene.cycles.max_bounces = 20
    scene.cycles.diffuse_bounces = 6
    scene.cycles.glossy_bounces = 10
    scene.cycles.transmission_bounces = 20
    scene.cycles.volume_bounces = 2
    scene.cycles.transparent_max_bounces = 24
    scene.cycles.sample_clamp_indirect = 10.0
    scene.cycles.use_denoising = True
    try:
        scene.cycles.denoiser = "OPTIX" if chosen == "OPTIX" else "OPENIMAGEDENOISE"
    except Exception:
        scene.cycles.denoiser = "OPENIMAGEDENOISE"
    try:
        scene.cycles.denoising_input_passes = "RGB_ALBEDO_NORMAL"
    except Exception:
        pass

    scene.view_settings.view_transform = "AgX"
    try:
        scene.view_settings.look = "AgX - Medium High Contrast"
    except Exception:
        try:
            scene.view_settings.look = "AgX - Base Contrast"
        except Exception:
            scene.view_settings.look = "None"
    scene.view_settings.exposure = 0.0
    return chosen


def _setup_studio_stage(
    backdrop: str,
    vmin: tuple[float, float, float],
    vmax: tuple[float, float, float],
    floor_shadow: bool,
) -> list[Any]:
    import bpy
    from mathutils import Vector

    created: list[Any] = []
    scene = bpy.context.scene
    cx = 0.5 * (vmin[0] + vmax[0])
    cy = 0.5 * (vmin[1] + vmax[1])
    z_min = vmin[2]
    span = max(0.6, vmax[0] - vmin[0], vmax[1] - vmin[1], vmax[2] - vmin[2])

    # World background
    world = bpy.data.worlds.new("CinemaWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if backdrop == "cinema_light":
        bg.inputs["Color"].default_value = (0.78, 0.82, 0.88, 1.0)
        bg.inputs["Strength"].default_value = 0.26
        scene.render.film_transparent = False
        scene.view_settings.exposure = -0.50
    elif backdrop == "transparent":
        bg.inputs["Color"].default_value = (0.86, 0.90, 0.96, 1.0)
        bg.inputs["Strength"].default_value = 0.22
        scene.render.film_transparent = True
        scene.view_settings.exposure = -0.50
    else:
        bg.inputs["Color"].default_value = (0.010, 0.012, 0.018, 1.0)
        bg.inputs["Strength"].default_value = 0.18
        scene.render.film_transparent = False
        scene.view_settings.exposure = -0.60

    # Studio floor disk (seamless radius so no finite floor edge enters the frustum)
    if backdrop != "transparent" or floor_shadow:
        bpy.ops.mesh.primitive_circle_add(
            vertices=96,
            radius=span * 36.0,
            fill_type="NGON",
            location=(cx, cy, z_min - 0.0005),
        )
        floor = bpy.context.active_object
        floor.name = "CinemaFloor"
        if backdrop == "transparent":
            floor.is_shadow_catcher = True
            fmat = bpy.data.materials.new("FloorCatcher")
            fmat.use_nodes = True
            floor.data.materials.append(fmat)
        elif backdrop == "cinema_light":
            fmat = bpy.data.materials.new("FloorLight")
            fmat.use_nodes = True
            fbsdf = fmat.node_tree.nodes.get("Principled BSDF")
            _set_input(fbsdf, "Base Color", (0.84, 0.87, 0.91, 1.0))
            _set_input(fbsdf, "Roughness", 0.42)
            floor.data.materials.append(fmat)
        else:
            fmat = bpy.data.materials.new("FloorDark")
            fmat.use_nodes = True
            fbsdf = fmat.node_tree.nodes.get("Principled BSDF")
            _set_input(fbsdf, "Base Color", (0.012, 0.015, 0.022, 1.0))
            _set_input(fbsdf, "Roughness", 0.35)
            _set_input(fbsdf, "Coat Weight", 0.0)
            floor.data.materials.append(fmat)
        created.append(floor)

    # 4 physical rectangular studio area softboxes (invisible to camera rays)
    center_tgt = Vector((cx, cy, z_min + 0.38 * (vmax[2] - z_min)))
    light_specs = [
        ("KeySoftbox", (cx + span * 1.45, cy - span * 1.65, z_min + span * 1.65), (3.2, 2.1), 68.0 * (span ** 2), (1.00, 0.96, 0.90)),
        ("FillStrip", (cx - span * 1.95, cy - span * 0.90, z_min + span * 1.05), (1.8, 3.4), 28.0 * (span ** 2), (0.76, 0.87, 1.00)),
        ("RimKicker", (cx - span * 0.55, cy + span * 1.85, z_min + span * 1.45), (3.6, 1.1), 58.0 * (span ** 2), (0.94, 0.97, 1.00)),
        ("GalleryWash", (cx + span * 0.35, cy - span * 1.35, z_min + span * 2.25), (3.0, 2.2), 24.0 * (span ** 2), (0.98, 0.98, 1.00)),
    ]
    if backdrop == "cinema_light" or backdrop == "transparent":
        light_specs[0] = ("KeySoftbox", light_specs[0][1], light_specs[0][2], light_specs[0][3] * 1.18, light_specs[0][4])
        light_specs[1] = ("FillStrip", light_specs[1][1], light_specs[1][2], light_specs[1][3] * 1.35, light_specs[1][4])

    for name, loc, (sx, sy), energy, col in light_specs:
        ldata = bpy.data.lights.new(name=name, type="AREA")
        ldata.shape = "RECTANGLE"
        ldata.size = sx * (span / 1.4)
        ldata.size_y = sy * (span / 1.4)
        ldata.energy = energy
        ldata.color = col
        lobj = bpy.data.objects.new(name, ldata)
        scene.collection.objects.link(lobj)
        lobj.location = Vector(loc)
        direction = center_tgt - lobj.location
        lobj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
        lobj.visible_camera = False
        created.append(lobj)

    return created


def _set_openscad_camera(view: dict[str, Any]) -> None:
    import bpy
    from mathutils import Euler, Matrix, Vector

    cam_str = view.get("camera", [0, 0, 200, 65, 0, 35, 3000])
    if isinstance(cam_str, str):
        vals = [float(x) for x in cam_str.split(",")]
    else:
        vals = [float(x) for x in cam_str]
    tx, ty, tz, rx, ry, rz, dist = vals
    fov_deg = float(view.get("fov", 22.5))
    proj = str(view.get("projection", "p")).lower()

    cam_data = bpy.data.cameras.new("CinemaCam")
    cam_data.clip_start = 0.01
    cam_data.clip_end = 100.0
    if proj.startswith("o"):
        cam_data.type = "ORTHO"
        cam_data.ortho_scale = 2.0 * (dist * 0.001) * math.tan(math.radians(fov_deg * 0.5))
    else:
        cam_data.type = "PERSP"
        cam_data.sensor_fit = "VERTICAL"
        cam_data.angle = math.radians(fov_deg)
        fstop = float(view.get("fstop", 0.0) or 0.0)
        if fstop > 0.0:
            cam_data.dof.use_dof = True
            cam_data.dof.aperture_fstop = fstop
            cam_data.dof.focus_distance = dist * 0.001

    cam_obj = bpy.data.objects.new("CinemaCam", cam_data)
    bpy.context.scene.collection.objects.link(cam_obj)
    bpy.context.scene.camera = cam_obj

    t_mat = Matrix.Translation((tx * 0.001, ty * 0.001, tz * 0.001))
    rz_mat = Matrix.Rotation(math.radians(rz), 4, "Z")
    ry_mat = Matrix.Rotation(math.radians(ry), 4, "Y")
    rx_mat = Matrix.Rotation(math.radians(rx), 4, "X")
    d_mat = Matrix.Translation((0.0, 0.0, dist * 0.001))
    cam_obj.matrix_world = t_mat @ rz_mat @ ry_mat @ rx_mat @ d_mat


def _run_blender_worker(job_path: Path) -> int:
    import bpy
    import numpy as np

    t0 = time.monotonic()
    job = json.loads(job_path.read_text(encoding="utf-8"))
    mesh_3mf = Path(job["mesh_3mf"])
    views = job["views"]
    result_path = Path(job["result_path"])

    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    device_used = _configure_cycles_gpu(scene)

    groups, vmin, vmax = _parse_3mf_groups(mesh_3mf)
    total_tris = 0
    for mat_key, (verts, faces) in groups.items():
        if len(faces) == 0:
            continue
        total_tris += len(faces)
        mesh = bpy.data.meshes.new(f"mesh_{mat_key}")
        mesh.from_pydata(verts.tolist(), [], faces.tolist())
        mesh.update()

        try:
            corner_n = _compute_crease_normals(verts, faces, 35.0)
            mesh.polygons.foreach_set("use_smooth", [True] * len(faces))
            mesh.normals_split_custom_set(corner_n.tolist())
        except Exception:
            try:
                mesh.normals_split_custom_set_from_vertices([(0, 0, 1)] * len(verts))
            except Exception:
                pass

        mat = _build_cycles_material(mat_key)
        mesh.materials.append(mat)
        obj = bpy.data.objects.new(f"obj_{mat_key}", mesh)
        scene.collection.objects.link(obj)

    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_depth = "8"

    outputs: list[dict[str, Any]] = []
    stage_objs: list[Any] = []
    for idx, view in enumerate(views):
        vt0 = time.monotonic()
        # Clean previous stage/camera objects
        for o in stage_objs:
            if o.name in bpy.data.objects:
                bpy.data.objects.remove(o, do_unlink=True)
        stage_objs.clear()
        for co in [o for o in list(bpy.data.objects) if o.type == "CAMERA"]:
            bpy.data.objects.remove(co, do_unlink=True)

        backdrop = str(view.get("backdrop", "cinema_dark")).lower()
        floor_shadow = bool(view.get("floor_shadow", True))
        stage_objs = _setup_studio_stage(backdrop, vmin, vmax, floor_shadow)
        _set_openscad_camera(view)

        scene.render.resolution_x = int(view.get("width", 1920))
        scene.render.resolution_y = int(view.get("height", 1080))
        scene.render.resolution_percentage = 100
        scene.cycles.samples = int(view.get("samples", 192))
        scene.render.image_settings.color_mode = "RGBA" if backdrop == "transparent" else "RGB"
        scene.render.filepath = str(view["output"])

        bpy.ops.render.render(write_still=True)
        outputs.append({
            "output": str(view["output"]),
            "width": scene.render.resolution_x,
            "height": scene.render.resolution_y,
            "samples": scene.cycles.samples,
            "backdrop": backdrop,
            "elapsed_s": round(time.monotonic() - vt0, 2),
        })

    result = {
        "device": device_used,
        "material_groups": len(groups),
        "total_triangles": total_tris,
        "outputs": outputs,
        "blender_elapsed_s": round(time.monotonic() - t0, 2),
    }
    result_path.write_text(json.dumps(result, indent=2), encoding="utf-8")
    return 0


def _main() -> int:
    if _is_inside_blender():
        argv = sys.argv
        if "--" in argv:
            argv = argv[argv.index("--") + 1 :]
        else:
            argv = []
        ap = argparse.ArgumentParser()
        ap.add_argument("--job", required=True)
        ns = ap.parse_args(argv)
        return _run_blender_worker(Path(ns.job))

    ap = argparse.ArgumentParser(description="RTX Cycles Cinema Path-Tracer for OpenSCAD FRC")
    ap.add_argument("--scad", required=True, help="Path to .scad file")
    ap.add_argument("--views-json", required=True, help="JSON list or @file.json of views")
    ap.add_argument("--params-json", default="", help="Optional JSON object or @file.json")
    ap.add_argument("--cache-dir", default="")
    ns = ap.parse_args()

    vj = ns.views_json.strip()
    if vj.startswith("@"):
        views = json.loads(Path(vj[1:]).read_text(encoding="utf-8-sig"))
    else:
        views = json.loads(vj)

    params: dict[str, Any] | None = None
    pj = ns.params_json.strip()
    if pj:
        params = json.loads(Path(pj[1:]).read_text(encoding="utf-8-sig")) if pj.startswith("@") else json.loads(pj)

    res = render_cinema(
        scad_path=ns.scad,
        views=views,
        params=params,
        cache_dir=ns.cache_dir or None,
    )
    print(json.dumps(res, indent=2))
    return 0 if res.get("ok") else 1


if __name__ == "__main__":
    raise SystemExit(_main())
