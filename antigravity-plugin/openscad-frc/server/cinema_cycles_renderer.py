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
    if sys.platform == "win32":
        search_roots = [
            Path(os.environ.get("PROGRAMFILES", r"C:\Program Files")) / "Blender Foundation",
            Path(os.environ.get("LOCALAPPDATA", "")) / "Programs" / "Blender Foundation",
            Path.home() / "tools",
        ]
        for root_dir in search_roots:
            if str(root_dir) and root_dir.is_dir():
                candidates = sorted(root_dir.rglob("blender.exe"), reverse=True)
                if candidates:
                    return candidates[0]
    elif sys.platform == "darwin":
        for candidate in (
            Path("/Applications/Blender.app/Contents/MacOS/Blender"),
            Path.home() / "Applications" / "Blender.app" / "Contents" / "MacOS" / "Blender",
        ):
            if candidate.is_file():
                return candidate
    else:
        for candidate in (
            Path("/usr/bin/blender"),
            Path("/usr/local/bin/blender"),
            Path("/snap/bin/blender"),
        ):
            if candidate.is_file():
                return candidate
    return None


def find_openscad_exe() -> Path | None:
    plugin_root = Path(__file__).resolve().parent.parent
    exe_name = "openscad.exe" if sys.platform == "win32" else "openscad"
    candidates: list[Path] = []
    for env_key in ("OPENSCAD_FRC_BIN", "OPENSCAD_EXE"):
        val = os.environ.get(env_key, "").strip()
        if val:
            candidates.append(Path(val))

    candidates.append(plugin_root / "bin" / exe_name)
    if sys.platform == "win32":
        local_app_data = os.environ.get("LOCALAPPDATA", "").strip()
        if local_app_data:
            candidates.append(Path(local_app_data) / "Programs" / "OpenSCAD-FRC" / "openscad.exe")
        candidates.extend([
            Path(os.environ.get("PROGRAMFILES", r"C:\Program Files")) / "OpenSCAD-FRC" / "openscad.exe",
            Path.home() / "builds" / "openscad-ucrt64" / "openscad.exe",
            Path.home() / "build" / "openscad-ucrt64" / "openscad.exe",
        ])
    elif sys.platform == "darwin":
        candidates.extend([
            Path("/Applications/OpenSCAD-FRC.app/Contents/MacOS/OpenSCAD"),
            Path.home() / "Applications" / "OpenSCAD-FRC.app" / "Contents" / "MacOS" / "OpenSCAD",
            Path("/Applications/OpenSCAD.app/Contents/MacOS/OpenSCAD"),
        ])
    else:
        candidates.extend([
            Path("/opt/openscad-frc/bin/openscad"),
            Path.home() / ".local" / "bin" / "openscad-frc",
            Path.home() / "build" / "openscad-linux" / "openscad",
        ])

    for candidate in candidates:
        if str(candidate) and candidate.is_file():
            return candidate

    for name in ("openscad-frc", "openscad", "openscad.exe", "openscad.com"):
        found = shutil.which(name)
        if found:
            return Path(found)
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
    path_entries = [str(exe.parent)]
    if sys.platform == "win32":
        msys_bin = Path(r"C:\msys64\ucrt64\bin")
        if msys_bin.is_dir():
            path_entries.insert(0, str(msys_bin))
    existing_path = env.get("PATH", "")
    if existing_path:
        path_entries.append(existing_path)
    env["PATH"] = os.pathsep.join(path_entries)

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


def _resolve_decal_specs(
    decals: list[dict[str, Any]] | None,
    base_dir: Path,
) -> list[dict[str, Any]]:
    resolved: list[dict[str, Any]] = []
    if not decals:
        return resolved
    for spec in decals:
        if not isinstance(spec, dict):
            continue
        item = dict(spec)
        img_raw = str(item.get("image", "")).strip()
        if img_raw:
            img_path = Path(img_raw)
            if not img_path.is_absolute():
                rel_candidate = (base_dir / img_path).resolve()
                if rel_candidate.is_file():
                    img_path = rel_candidate
                else:
                    img_path = img_path.resolve()
            item["image"] = str(img_path)
        resolved.append(item)
    return resolved


def render_cinema(
    scad_path: str | Path,
    views: list[dict[str, Any]],
    params: dict[str, Any] | None = None,
    decals: list[dict[str, Any]] | None = None,
    cache_dir: str | Path | None = None,
    blender_exe: str | Path | None = None,
    openscad_exe: str | Path | None = None,
    timeout_s: int = 900,
) -> dict[str, Any]:
    t0 = time.monotonic()
    b_exe = Path(blender_exe) if blender_exe else find_blender_exe()
    if b_exe is None or not b_exe.is_file():
        return {"ok": False, "error": "Blender executable not found (install BlenderFoundation.Blender or set BLENDER_EXE)"}

    s_path = Path(scad_path).resolve()
    c_dir = Path(cache_dir) if cache_dir else None
    o_exe = Path(openscad_exe) if openscad_exe else None

    try:
        mesh_3mf = export_cached_3mf(s_path, params=params, cache_dir=c_dir, openscad_exe=o_exe)
    except Exception as exc:
        return {"ok": False, "error": str(exc)}

    base_dir = s_path.parent
    resolved_decals = _resolve_decal_specs(decals, base_dir)
    job_views: list[dict[str, Any]] = []
    for v in views:
        vc = dict(v)
        out_p = Path(str(vc["output"])).resolve()
        out_p.parent.mkdir(parents=True, exist_ok=True)
        vc["output"] = str(out_p)
        if "decals" in vc and isinstance(vc["decals"], list):
            vc["decals"] = _resolve_decal_specs(vc["decals"], base_dir)
        job_views.append(vc)

    with tempfile.TemporaryDirectory(prefix="openscad_cycles_") as td:
        job_path = Path(td) / "job.json"
        result_path = Path(td) / "result.json"
        job: dict[str, Any] = {
            "mesh_3mf": str(mesh_3mf),
            "views": job_views,
            "result_path": str(result_path),
        }
        if resolved_decals:
            job["decals"] = resolved_decals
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
    for v in job_views:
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
    tex_coord.location = (-1000, -150)

    def _mix_rgba_inputs(mix_node: Any) -> tuple[Any, Any, Any, Any]:
        fac_in = next(i for i in mix_node.inputs if i.name == "Factor" and i.type == "VALUE")
        rgba_ins = [i for i in mix_node.inputs if i.type == "RGBA"]
        rgba_out = next(o for o in mix_node.outputs if o.type == "RGBA")
        return fac_in, rgba_ins[0], rgba_ins[1], rgba_out

    def attach_crevice_ao(
        base_rgba: tuple[float, float, float, float],
        dist_m: float = 0.045,
        strength: float = 0.40,
        samples: int = 16,
    ) -> Any:
        ao = nt.nodes.new("ShaderNodeAmbientOcclusion")
        ao.location = (-460, 220)
        ao.samples = samples
        ao.inputs["Distance"].default_value = dist_m
        mr = nt.nodes.new("ShaderNodeMapRange")
        mr.location = (-260, 220)
        mr.clamp = True
        mr.inputs["From Min"].default_value = 0.0
        mr.inputs["From Max"].default_value = 1.0
        mr.inputs["To Min"].default_value = max(0.0, 1.0 - strength)
        mr.inputs["To Max"].default_value = 1.0
        nt.links.new(ao.outputs["AO"], mr.inputs["Value"])

        mix_ao = nt.nodes.new("ShaderNodeMix")
        mix_ao.data_type = "RGBA"
        mix_ao.blend_type = "MULTIPLY"
        mix_ao.location = (-40, 180)
        fac_in, a_in, b_in, res_out = _mix_rgba_inputs(mix_ao)
        fac_in.default_value = 1.0
        a_in.default_value = base_rgba
        nt.links.new(mr.outputs["Result"], b_in)
        nt.links.new(res_out, bsdf.inputs["Base Color"])
        return mix_ao

    def attach_roughness_var(
        scale: float,
        r_min: float,
        r_max: float,
        detail: float = 4.0,
        roughness: float = 0.55,
    ) -> Any:
        r_noise = nt.nodes.new("ShaderNodeTexNoise")
        r_noise.location = (-560, 20)
        r_noise.inputs["Scale"].default_value = scale
        r_noise.inputs["Detail"].default_value = detail
        r_noise.inputs["Roughness"].default_value = roughness
        nt.links.new(tex_coord.outputs["Object"], r_noise.inputs["Vector"])
        r_map = nt.nodes.new("ShaderNodeMapRange")
        r_map.location = (-320, 20)
        r_map.clamp = True
        r_map.inputs["From Min"].default_value = 0.25
        r_map.inputs["From Max"].default_value = 0.75
        r_map.inputs["To Min"].default_value = r_min
        r_map.inputs["To Max"].default_value = r_max
        nt.links.new(r_noise.outputs["Fac"], r_map.inputs["Value"])
        nt.links.new(r_map.outputs["Result"], bsdf.inputs["Roughness"])
        return r_map

    def attach_bevel(radius_m: float, samples: int = 4) -> None:
        bev = nt.nodes.new("ShaderNodeBevel")
        bev.location = (-100, -320)
        bev.samples = samples
        bev.inputs["Radius"].default_value = radius_m
        nt.links.new(bev.outputs["Normal"], bsdf.inputs["Normal"])

    # 1. Optical Lexan / Polycarbonate (clear glass with micro-roughness & routed-edge glint)
    if alpha < 0.95:
        _set_input(bsdf, "Base Color", (0.94, 0.985, 1.0, 1.0))
        _set_input(bsdf, "Transmission Weight", 1.0)
        _set_input(bsdf, "IOR", 1.586)
        _set_input(bsdf, "Specular IOR Level", 0.55)
        _set_input(bsdf, "Coat Weight", 0.25)
        _set_input(bsdf, "Coat Roughness", 0.015)
        attach_roughness_var(scale=18.0, r_min=0.008, r_max=0.028, detail=4.0)
        attach_bevel(0.00018, 2)

        vol = nt.nodes.new("ShaderNodeVolumeAbsorption")
        vol.location = (200, -340)
        vol.inputs["Color"].default_value = (0.72, 0.90, 0.99, 1.0)
        vol.inputs["Density"].default_value = 3.2
        nt.links.new(vol.outputs["Volume"], out.inputs["Volume"])
        return mat

    # 2. 1000D Cordura bumper fabric (low-Z crimson)
    if is_cordura:
        attach_crevice_ao((lin_r * 0.58, lin_g * 0.25, lin_b * 0.25, 1.0), dist_m=0.05, strength=0.45)
        _set_input(bsdf, "Metallic", 0.0)
        _set_input(bsdf, "Sheen Weight", 0.05)
        _set_input(bsdf, "Sheen Roughness", 0.50)
        _set_input(bsdf, "Sheen Tint", (0.55, 0.04, 0.05, 1.0))
        _set_input(bsdf, "Specular IOR Level", 0.22)
        attach_roughness_var(scale=6.5, r_min=0.60, r_max=0.74, detail=3.0)

        macro_n = nt.nodes.new("ShaderNodeTexNoise")
        macro_n.location = (-740, -340)
        macro_n.inputs["Scale"].default_value = 6.5
        macro_n.inputs["Detail"].default_value = 3.0
        nt.links.new(tex_coord.outputs["Object"], macro_n.inputs["Vector"])

        wave_x = nt.nodes.new("ShaderNodeTexWave")
        wave_x.location = (-550, -120)
        wave_x.wave_type = "BANDS"
        wave_x.bands_direction = "X"
        wave_x.inputs["Scale"].default_value = 420.0
        wave_x.inputs["Distortion"].default_value = 0.5
        wave_y = nt.nodes.new("ShaderNodeTexWave")
        wave_y.location = (-550, -320)
        wave_y.wave_type = "BANDS"
        wave_y.bands_direction = "Z"
        wave_y.inputs["Scale"].default_value = 420.0
        wave_y.inputs["Distortion"].default_value = 0.5
        nt.links.new(tex_coord.outputs["Object"], wave_x.inputs["Vector"])
        nt.links.new(tex_coord.outputs["Object"], wave_y.inputs["Vector"])

        mix_w = nt.nodes.new("ShaderNodeMath")
        mix_w.location = (-320, -220)
        mix_w.operation = "MULTIPLY"
        nt.links.new(wave_x.outputs["Fac"], mix_w.inputs[0])
        nt.links.new(wave_y.outputs["Fac"], mix_w.inputs[1])

        bev = nt.nodes.new("ShaderNodeBevel")
        bev.location = (-480, -480)
        bev.samples = 4
        bev.inputs["Radius"].default_value = 0.0006

        bump_macro = nt.nodes.new("ShaderNodeBump")
        bump_macro.location = (-260, -420)
        bump_macro.inputs["Strength"].default_value = 0.035
        bump_macro.inputs["Distance"].default_value = 0.0012
        nt.links.new(macro_n.outputs["Fac"], bump_macro.inputs["Height"])
        nt.links.new(bev.outputs["Normal"], bump_macro.inputs["Normal"])

        bump = nt.nodes.new("ShaderNodeBump")
        bump.location = (-80, -220)
        bump.inputs["Strength"].default_value = 0.09
        bump.inputs["Distance"].default_value = 0.00035
        nt.links.new(mix_w.outputs["Value"], bump.inputs["Height"])
        nt.links.new(bump_macro.outputs["Normal"], bump.inputs["Normal"])
        nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
        return mat

    # 3. Draped Satin Royal-Blue FIRST Winner Banner (#0F4BCB)
    if sb > 0.55 and sr < 0.22 and sg < 0.45:
        base_blue = (lin_r * 0.66, lin_g * 0.70, lin_b * 0.90, 1.0)
        _set_input(bsdf, "Metallic", 0.0)
        _set_input(bsdf, "Anisotropic", 0.35)
        _set_input(bsdf, "Sheen Weight", 0.26)
        _set_input(bsdf, "Sheen Roughness", 0.45)
        _set_input(bsdf, "Sheen Tint", (0.20, 0.42, 0.95, 1.0))
        _set_input(bsdf, "Specular IOR Level", 0.32)

        # Vertical hanging cloth drape waves (no mesh displacement so text stays flush)
        drape_a = nt.nodes.new("ShaderNodeTexWave")
        drape_a.location = (-780, 120)
        drape_a.wave_type = "BANDS"
        drape_a.bands_direction = "X"
        drape_a.inputs["Scale"].default_value = 2.8
        drape_a.inputs["Distortion"].default_value = 2.2
        drape_a.inputs["Detail"].default_value = 2.0
        nt.links.new(tex_coord.outputs["Object"], drape_a.inputs["Vector"])

        drape_b = nt.nodes.new("ShaderNodeTexWave")
        drape_b.location = (-780, -80)
        drape_b.wave_type = "BANDS"
        drape_b.bands_direction = "X"
        drape_b.inputs["Scale"].default_value = 6.5
        drape_b.inputs["Distortion"].default_value = 1.4
        drape_b.inputs["Detail"].default_value = 1.0
        nt.links.new(tex_coord.outputs["Object"], drape_b.inputs["Vector"])

        drape_mix = nt.nodes.new("ShaderNodeMix")
        drape_mix.data_type = "FLOAT"
        drape_mix.location = (-540, 40)
        drape_mix.inputs["Factor"].default_value = 0.30
        nt.links.new(drape_a.outputs["Fac"], drape_mix.inputs["A"])
        nt.links.new(drape_b.outputs["Fac"], drape_mix.inputs["B"])

        # Subtle fold darkening/crest boost on Base Color
        fold_col = nt.nodes.new("ShaderNodeMapRange")
        fold_col.location = (-340, 220)
        fold_col.clamp = True
        fold_col.inputs["From Min"].default_value = 0.0
        fold_col.inputs["From Max"].default_value = 1.0
        fold_col.inputs["To Min"].default_value = 0.68
        fold_col.inputs["To Max"].default_value = 1.06
        nt.links.new(drape_mix.outputs["Result"], fold_col.inputs["Value"])

        col_mul = nt.nodes.new("ShaderNodeMix")
        col_mul.data_type = "RGBA"
        col_mul.blend_type = "MULTIPLY"
        col_mul.location = (-120, 220)
        fac_in, a_in, b_in, res_out = _mix_rgba_inputs(col_mul)
        fac_in.default_value = 1.0
        a_in.default_value = base_blue
        nt.links.new(fold_col.outputs["Result"], b_in)
        nt.links.new(res_out, bsdf.inputs["Base Color"])

        # Fold-modulated satin roughness
        fold_r = nt.nodes.new("ShaderNodeMapRange")
        fold_r.location = (-340, 40)
        fold_r.clamp = True
        fold_r.inputs["From Min"].default_value = 0.0
        fold_r.inputs["From Max"].default_value = 1.0
        fold_r.inputs["To Min"].default_value = 0.52
        fold_r.inputs["To Max"].default_value = 0.30
        nt.links.new(drape_mix.outputs["Result"], fold_r.inputs["Value"])
        nt.links.new(fold_r.outputs["Result"], bsdf.inputs["Roughness"])

        # Macro drape bump chained into fine nylon weave bump
        bump_drape = nt.nodes.new("ShaderNodeBump")
        bump_drape.location = (-320, -180)
        bump_drape.inputs["Strength"].default_value = 0.42
        bump_drape.inputs["Distance"].default_value = 0.010
        nt.links.new(drape_mix.outputs["Result"], bump_drape.inputs["Height"])

        noise = nt.nodes.new("ShaderNodeTexNoise")
        noise.location = (-540, -320)
        noise.inputs["Scale"].default_value = 950.0
        noise.inputs["Detail"].default_value = 4.0
        nt.links.new(tex_coord.outputs["Object"], noise.inputs["Vector"])

        bump = nt.nodes.new("ShaderNodeBump")
        bump.location = (-100, -220)
        bump.inputs["Strength"].default_value = 0.045
        bump.inputs["Distance"].default_value = 0.00025
        nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
        nt.links.new(bump_drape.outputs["Normal"], bump.inputs["Normal"])
        nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
        return mat

    # 4. Bead-blasted black anodize (R23-0303 Twin Happy Faces, black plates)
    if lum < 0.16 and sat < 0.25:
        attach_crevice_ao((max(lin_r, 0.012), max(lin_g, 0.012), max(lin_b, 0.014), 1.0), dist_m=0.038, strength=0.40)
        _set_input(bsdf, "Metallic", 0.78)
        attach_roughness_var(scale=16.0, r_min=0.23, r_max=0.37, detail=4.0)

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
        attach_crevice_ao((lin_r, lin_g * 0.90, lin_b, 1.0), dist_m=0.035, strength=0.38)
        _set_input(bsdf, "Metallic", 0.0)
        _set_input(bsdf, "Subsurface Weight", 0.18)
        _set_input(bsdf, "Coat Weight", 0.14)
        attach_roughness_var(scale=20.0, r_min=0.30, r_max=0.44, detail=4.0)
        attach_bevel(0.00035, 3)
        return mat

    # 6. Brushed 6061-T6 aluminum & stainless steel
    if sat < 0.14 and 0.25 <= lum <= 0.92:
        attach_crevice_ao((lin_r, lin_g, lin_b, 1.0), dist_m=0.042, strength=0.42)
        _set_input(bsdf, "Metallic", 0.94)
        _set_input(bsdf, "Anisotropic", 0.58)
        attach_roughness_var(scale=14.0, r_min=0.14, r_max=0.27, detail=5.0)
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
        attach_crevice_ao((0.91, 0.92, 0.94, 1.0), dist_m=0.025, strength=0.35)
        _set_input(bsdf, "Metallic", 0.05)
        _set_input(bsdf, "Roughness", 0.30)
        _set_input(bsdf, "Sheen Weight", 0.30)
        noise = nt.nodes.new("ShaderNodeTexNoise")
        noise.location = (-520, -200)
        noise.inputs["Scale"].default_value = 650.0
        noise.inputs["Detail"].default_value = 4.0
        nt.links.new(tex_coord.outputs["Object"], noise.inputs["Vector"])
        bev = nt.nodes.new("ShaderNodeBevel")
        bev.location = (-460, -380)
        bev.samples = 2
        bev.inputs["Radius"].default_value = 0.00020
        bump = nt.nodes.new("ShaderNodeBump")
        bump.location = (-200, -200)
        bump.inputs["Strength"].default_value = 0.04
        bump.inputs["Distance"].default_value = 0.0002
        nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
        nt.links.new(bev.outputs["Normal"], bump.inputs["Normal"])
        nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
        return mat

    # 8a. Warm satin machined brass / gold hardware
    if sr > 0.85 and sg > 0.70 and sb < 0.65:
        attach_crevice_ao((lin_r, lin_g, lin_b, 1.0), dist_m=0.038, strength=0.38)
        _set_input(bsdf, "Metallic", 0.96)
        _set_input(bsdf, "Anisotropic", 0.32)
        attach_roughness_var(scale=18.0, r_min=0.18, r_max=0.28, detail=4.0)
        attach_bevel(0.00022, 3)
        return mat

    # 8b. Anodized crimson aluminum & saturated accents
    attach_crevice_ao((lin_r, lin_g, lin_b, 1.0), dist_m=0.04, strength=0.40)
    _set_input(bsdf, "Metallic", 0.72 if sat > 0.45 else 0.25)
    _set_input(bsdf, "Coat Weight", 0.22 if sat > 0.45 else 0.05)
    if sat > 0.45:
        attach_roughness_var(scale=16.0, r_min=0.19, r_max=0.32, detail=4.0)
    else:
        attach_roughness_var(scale=16.0, r_min=0.32, r_max=0.46, detail=4.0)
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
    floor_style: str = "studio_concrete",
    hdri_name: str = "",
    hdri_rotation_deg: float = 35.0,
    hdri_strength: float | None = None,
) -> list[Any]:
    import bpy
    from mathutils import Vector

    created: list[Any] = []
    scene = bpy.context.scene
    cx = 0.5 * (vmin[0] + vmax[0])
    cy = 0.5 * (vmin[1] + vmax[1])
    z_min = vmin[2]
    span = max(0.6, vmax[0] - vmin[0], vmax[1] - vmin[1], vmax[2] - vmin[2])

    # World HDRI with camera-ray separation (rich metallic/Lexan reflections, clean backdrop)
    world = bpy.data.worlds.new("CinemaWorld")
    scene.world = world
    world.use_nodes = True
    wnt = world.node_tree
    wnt.nodes.clear()
    w_out = wnt.nodes.new("ShaderNodeOutputWorld")
    w_out.location = (600, 0)

    if backdrop == "cinema_light":
        cam_col = (0.78, 0.82, 0.88, 1.0)
        cam_str = 0.26
        default_env_str = 0.90
        scene.render.film_transparent = False
        scene.view_settings.exposure = -0.50
    elif backdrop == "transparent":
        cam_col = (0.86, 0.90, 0.96, 1.0)
        cam_str = 0.22
        default_env_str = 0.85
        scene.render.film_transparent = True
        scene.view_settings.exposure = -0.50
    else:
        cam_col = (0.007, 0.009, 0.014, 1.0)
        cam_str = 1.0
        default_env_str = 0.58 if floor_style == "frc_carpet" else 0.62
        scene.render.film_transparent = False
        scene.view_settings.exposure = -0.55

    env_str = float(hdri_strength) if hdri_strength is not None else default_env_str
    exr_dir = Path(bpy.utils.resource_path("LOCAL")) / "datafiles" / "studiolights" / "world"
    chosen_hdri = hdri_name.strip() if hdri_name else "studio.exr"
    custom_hdri = Path(chosen_hdri)
    if custom_hdri.is_file():
        exr_path = custom_hdri
    else:
        exr_path = exr_dir / chosen_hdri
        if not exr_path.is_file():
            exr_path = exr_dir / "studio.exr"
    has_hdri = exr_path.is_file()

    bg_cam = wnt.nodes.new("ShaderNodeBackground")
    bg_cam.location = (180, -140)
    bg_cam.inputs["Color"].default_value = cam_col
    bg_cam.inputs["Strength"].default_value = cam_str

    if has_hdri:
        w_tc = wnt.nodes.new("ShaderNodeTexCoord")
        w_tc.location = (-680, 120)
        w_map = wnt.nodes.new("ShaderNodeMapping")
        w_map.location = (-460, 120)
        w_map.inputs["Rotation"].default_value = (0.0, 0.0, math.radians(hdri_rotation_deg))
        w_env = wnt.nodes.new("ShaderNodeTexEnvironment")
        w_env.location = (-180, 120)
        w_env.image = bpy.data.images.load(str(exr_path), check_existing=True)
        bg_env = wnt.nodes.new("ShaderNodeBackground")
        bg_env.location = (180, 120)
        bg_env.inputs["Strength"].default_value = env_str
        w_lp = wnt.nodes.new("ShaderNodeLightPath")
        w_lp.location = (180, 320)
        w_mix = wnt.nodes.new("ShaderNodeMixShader")
        w_mix.location = (400, 40)

        wnt.links.new(w_tc.outputs["Generated"], w_map.inputs["Vector"])
        wnt.links.new(w_map.outputs["Vector"], w_env.inputs["Vector"])
        wnt.links.new(w_env.outputs["Color"], bg_env.inputs["Color"])
        wnt.links.new(w_lp.outputs["Is Camera Ray"], w_mix.inputs["Fac"])
        wnt.links.new(bg_env.outputs["Background"], w_mix.inputs[1])
        wnt.links.new(bg_cam.outputs["Background"], w_mix.inputs[2])
        wnt.links.new(w_mix.outputs["Shader"], w_out.inputs["Surface"])
    else:
        wnt.links.new(bg_cam.outputs["Background"], w_out.inputs["Surface"])

    # Helper for Blender 5.x ShaderNodeMix RGBA sockets
    def _mix_rgba(nt: Any, blend_type: str, loc: tuple[float, float]) -> tuple[Any, Any, Any, Any, Any]:
        node = nt.nodes.new("ShaderNodeMix")
        node.data_type = "RGBA"
        node.blend_type = blend_type
        node.location = loc
        fac_in = next(i for i in node.inputs if i.name == "Factor" and i.type == "VALUE")
        rgba_ins = [i for i in node.inputs if i.type == "RGBA"]
        rgba_out = next(o for o in node.outputs if o.type == "RGBA")
        return node, fac_in, rgba_ins[0], rgba_ins[1], rgba_out

    # Studio / arena floor disk (seamless radius so no finite floor edge enters the frustum)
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
        elif backdrop == "cinema_light" or floor_style == "seamless":
            fmat = bpy.data.materials.new("FloorSeamless")
            fmat.use_nodes = True
            fbsdf = fmat.node_tree.nodes.get("Principled BSDF")
            if backdrop == "cinema_light":
                _set_input(fbsdf, "Base Color", (0.84, 0.87, 0.91, 1.0))
                _set_input(fbsdf, "Roughness", 0.42)
            else:
                _set_input(fbsdf, "Base Color", (0.012, 0.015, 0.022, 1.0))
                _set_input(fbsdf, "Roughness", 0.35)
                _set_input(fbsdf, "Coat Weight", 0.0)
            floor.data.materials.append(fmat)
        elif floor_style == "frc_carpet":
            fmat = bpy.data.materials.new("FloorFRCCarpet")
            fmat.use_nodes = True
            fnt = fmat.node_tree
            fnt.nodes.clear()
            fout = fnt.nodes.new("ShaderNodeOutputMaterial")
            fout.location = (700, 0)
            fbsdf = fnt.nodes.new("ShaderNodeBsdfPrincipled")
            fbsdf.location = (360, 0)
            fnt.links.new(fbsdf.outputs["BSDF"], fout.inputs["Surface"])

            ftc = fnt.nodes.new("ShaderNodeTexCoord")
            ftc.location = (-1100, 120)
            fgeo = fnt.nodes.new("ShaderNodeNewGeometry")
            fgeo.location = (-1100, -240)

            # Radial spotlight pool in floor object space (centered on robot+banner)
            sep_obj = fnt.nodes.new("ShaderNodeSeparateXYZ")
            sep_obj.location = (-860, 260)
            fnt.links.new(ftc.outputs["Object"], sep_obj.inputs["Vector"])
            comb_xy = fnt.nodes.new("ShaderNodeCombineXYZ")
            comb_xy.location = (-680, 260)
            fnt.links.new(sep_obj.outputs["X"], comb_xy.inputs["X"])
            fnt.links.new(sep_obj.outputs["Y"], comb_xy.inputs["Y"])
            rad_len = fnt.nodes.new("ShaderNodeVectorMath")
            rad_len.operation = "LENGTH"
            rad_len.location = (-500, 260)
            fnt.links.new(comb_xy.outputs["Vector"], rad_len.inputs[0])
            pool_map = fnt.nodes.new("ShaderNodeMapRange")
            pool_map.location = (-320, 260)
            pool_map.clamp = True
            pool_map.inputs["From Min"].default_value = 0.55
            pool_map.inputs["From Max"].default_value = 3.40
            pool_map.inputs["To Min"].default_value = 1.0
            pool_map.inputs["To Max"].default_value = 0.04
            fnt.links.new(rad_len.outputs["Value"], pool_map.inputs["Value"])

            # Cool charcoal FRC loop-pile carpet color breakup
            n_heather = fnt.nodes.new("ShaderNodeTexNoise")
            n_heather.location = (-860, 40)
            n_heather.inputs["Scale"].default_value = 85.0
            n_heather.inputs["Detail"].default_value = 8.0
            fnt.links.new(ftc.outputs["Object"], n_heather.inputs["Vector"])

            n_scuff = fnt.nodes.new("ShaderNodeTexNoise")
            n_scuff.location = (-860, -140)
            n_scuff.inputs["Scale"].default_value = 2.6
            n_scuff.inputs["Detail"].default_value = 5.0
            fnt.links.new(ftc.outputs["Object"], n_scuff.inputs["Vector"])

            scuff_mix = fnt.nodes.new("ShaderNodeMix")
            scuff_mix.data_type = "FLOAT"
            scuff_mix.location = (-620, 0)
            scuff_mix.inputs["Factor"].default_value = 0.45
            fnt.links.new(n_heather.outputs["Fac"], scuff_mix.inputs["A"])
            fnt.links.new(n_scuff.outputs["Fac"], scuff_mix.inputs["B"])

            _, fc_fac, fc_a, fc_b, fc_out = _mix_rgba(fnt, "MIX", (-400, 40))
            fc_a.default_value = (0.022, 0.024, 0.028, 1.0)
            fc_b.default_value = (0.046, 0.049, 0.055, 1.0)
            fnt.links.new(scuff_mix.outputs["Result"], fc_fac)

            # 2-inch (0.0508 m) Red Alliance gaff tape line in world space at y = -0.68 m
            sep_w = fnt.nodes.new("ShaderNodeSeparateXYZ")
            sep_w.location = (-860, -340)
            fnt.links.new(fgeo.outputs["Position"], sep_w.inputs["Vector"])
            add_y = fnt.nodes.new("ShaderNodeMath")
            add_y.operation = "ADD"
            add_y.location = (-680, -340)
            add_y.inputs[1].default_value = 0.68
            fnt.links.new(sep_w.outputs["Y"], add_y.inputs[0])
            abs_y = fnt.nodes.new("ShaderNodeMath")
            abs_y.operation = "ABSOLUTE"
            abs_y.location = (-520, -340)
            fnt.links.new(add_y.outputs["Value"], abs_y.inputs[0])
            tape_mask = fnt.nodes.new("ShaderNodeMath")
            tape_mask.operation = "LESS_THAN"
            tape_mask.location = (-360, -340)
            tape_mask.inputs[1].default_value = 0.0254
            fnt.links.new(abs_y.outputs["Value"], tape_mask.inputs[0])

            _, tp_fac, tp_a, tp_b, tp_out = _mix_rgba(fnt, "MIX", (-140, 20))
            tp_b.default_value = (0.26, 0.015, 0.015, 1.0)
            fnt.links.new(tape_mask.outputs["Value"], tp_fac)
            fnt.links.new(fc_out, tp_a)

            _, pool_fac, pool_a, pool_b, pool_out = _mix_rgba(fnt, "MULTIPLY", (80, 140))
            pool_fac.default_value = 1.0
            fnt.links.new(tp_out, pool_a)
            fnt.links.new(pool_map.outputs["Result"], pool_b)
            fnt.links.new(pool_out, fbsdf.inputs["Base Color"])

            # Roughness: 0.92 on carpet, 0.36 on gaff tape
            r_map = fnt.nodes.new("ShaderNodeMapRange")
            r_map.location = (80, -60)
            r_map.clamp = True
            r_map.inputs["From Min"].default_value = 0.0
            r_map.inputs["From Max"].default_value = 1.0
            r_map.inputs["To Min"].default_value = 0.92
            r_map.inputs["To Max"].default_value = 0.36
            fnt.links.new(tape_mask.outputs["Value"], r_map.inputs["Value"])
            fnt.links.new(r_map.outputs["Result"], fbsdf.inputs["Roughness"])

            _set_input(fbsdf, "Sheen Weight", 0.22)
            _set_input(fbsdf, "Sheen Roughness", 0.65)
            _set_input(fbsdf, "Specular IOR Level", 0.12)

            # Layered Voronoi + Noise pile bump (resolves cleanly at 4K), attenuated over gaff tape
            vor = fnt.nodes.new("ShaderNodeTexVoronoi")
            vor.location = (-660, -520)
            vor.inputs["Scale"].default_value = 115.0
            vor.inputs["Randomness"].default_value = 0.85
            fnt.links.new(ftc.outputs["Object"], vor.inputs["Vector"])

            n_pile = fnt.nodes.new("ShaderNodeTexNoise")
            n_pile.location = (-660, -700)
            n_pile.inputs["Scale"].default_value = 38.0
            n_pile.inputs["Detail"].default_value = 10.0
            n_pile.inputs["Roughness"].default_value = 0.72
            fnt.links.new(ftc.outputs["Object"], n_pile.inputs["Vector"])

            pile_mix = fnt.nodes.new("ShaderNodeMix")
            pile_mix.data_type = "FLOAT"
            pile_mix.location = (-400, -580)
            pile_mix.inputs["Factor"].default_value = 0.45
            fnt.links.new(vor.outputs["Distance"], pile_mix.inputs["A"])
            fnt.links.new(n_pile.outputs["Fac"], pile_mix.inputs["B"])

            bstr_map = fnt.nodes.new("ShaderNodeMapRange")
            bstr_map.location = (-160, -480)
            bstr_map.clamp = True
            bstr_map.inputs["From Min"].default_value = 0.0
            bstr_map.inputs["From Max"].default_value = 1.0
            bstr_map.inputs["To Min"].default_value = 0.48
            bstr_map.inputs["To Max"].default_value = 0.48 * 0.15
            fnt.links.new(tape_mask.outputs["Value"], bstr_map.inputs["Value"])

            fbump = fnt.nodes.new("ShaderNodeBump")
            fbump.location = (80, -340)
            fbump.inputs["Distance"].default_value = 0.004
            fnt.links.new(bstr_map.outputs["Result"], fbump.inputs["Strength"])
            fnt.links.new(pile_mix.outputs["Result"], fbump.inputs["Height"])
            fnt.links.new(fbump.outputs["Normal"], fbsdf.inputs["Normal"])
            floor.data.materials.append(fmat)
        else:
            # Default dark troweled studio epoxy concrete sweep with spotlight pool
            fmat = bpy.data.materials.new("FloorStudioConcrete")
            fmat.use_nodes = True
            fnt = fmat.node_tree
            fnt.nodes.clear()
            fout = fnt.nodes.new("ShaderNodeOutputMaterial")
            fout.location = (640, 0)
            fbsdf = fnt.nodes.new("ShaderNodeBsdfPrincipled")
            fbsdf.location = (300, 0)
            fnt.links.new(fbsdf.outputs["BSDF"], fout.inputs["Surface"])

            ftc = fnt.nodes.new("ShaderNodeTexCoord")
            ftc.location = (-980, 0)

            # Radial spotlight pool falloff around (cx, cy)
            sep_obj = fnt.nodes.new("ShaderNodeSeparateXYZ")
            sep_obj.location = (-740, 240)
            fnt.links.new(ftc.outputs["Object"], sep_obj.inputs["Vector"])
            comb_xy = fnt.nodes.new("ShaderNodeCombineXYZ")
            comb_xy.location = (-560, 240)
            fnt.links.new(sep_obj.outputs["X"], comb_xy.inputs["X"])
            fnt.links.new(sep_obj.outputs["Y"], comb_xy.inputs["Y"])
            rad_len = fnt.nodes.new("ShaderNodeVectorMath")
            rad_len.operation = "LENGTH"
            rad_len.location = (-380, 240)
            fnt.links.new(comb_xy.outputs["Vector"], rad_len.inputs[0])
            pool_map = fnt.nodes.new("ShaderNodeMapRange")
            pool_map.location = (-200, 240)
            pool_map.clamp = True
            pool_map.inputs["From Min"].default_value = 0.45
            pool_map.inputs["From Max"].default_value = 3.20
            pool_map.inputs["To Min"].default_value = 1.0
            pool_map.inputs["To Max"].default_value = 0.10
            fnt.links.new(rad_len.outputs["Value"], pool_map.inputs["Value"])

            # Mottled dark slate concrete base
            n_macro = fnt.nodes.new("ShaderNodeTexNoise")
            n_macro.location = (-740, 40)
            n_macro.inputs["Scale"].default_value = 2.2
            n_macro.inputs["Detail"].default_value = 5.0
            fnt.links.new(ftc.outputs["Object"], n_macro.inputs["Vector"])

            n_micro = fnt.nodes.new("ShaderNodeTexNoise")
            n_micro.location = (-740, -140)
            n_micro.inputs["Scale"].default_value = 28.0
            n_micro.inputs["Detail"].default_value = 6.0
            fnt.links.new(ftc.outputs["Object"], n_micro.inputs["Vector"])

            m_mix = fnt.nodes.new("ShaderNodeMix")
            m_mix.data_type = "FLOAT"
            m_mix.location = (-500, 0)
            m_mix.inputs["Factor"].default_value = 0.35
            fnt.links.new(n_macro.outputs["Fac"], m_mix.inputs["A"])
            fnt.links.new(n_micro.outputs["Fac"], m_mix.inputs["B"])

            _, cb_fac, cb_a, cb_b, cb_out = _mix_rgba(fnt, "MIX", (-240, 20))
            cb_a.default_value = (0.016, 0.019, 0.026, 1.0)
            cb_b.default_value = (0.032, 0.036, 0.045, 1.0)
            fnt.links.new(m_mix.outputs["Result"], cb_fac)

            _, cp_fac, cp_a, cp_b, cp_out = _mix_rgba(fnt, "MULTIPLY", (20, 140))
            cp_fac.default_value = 1.0
            fnt.links.new(cb_out, cp_a)
            fnt.links.new(pool_map.outputs["Result"], cp_b)
            fnt.links.new(cp_out, fbsdf.inputs["Base Color"])

            # Micro-scuff roughness breakup
            n_scuff = fnt.nodes.new("ShaderNodeTexNoise")
            n_scuff.location = (-500, -240)
            n_scuff.inputs["Scale"].default_value = 3.5
            n_scuff.inputs["Detail"].default_value = 6.0
            n_scuff.inputs["Roughness"].default_value = 0.65
            fnt.links.new(ftc.outputs["Object"], n_scuff.inputs["Vector"])
            r_map = fnt.nodes.new("ShaderNodeMapRange")
            r_map.location = (-200, -220)
            r_map.clamp = True
            r_map.inputs["From Min"].default_value = 0.25
            r_map.inputs["From Max"].default_value = 0.75
            r_map.inputs["To Min"].default_value = 0.18
            r_map.inputs["To Max"].default_value = 0.46
            fnt.links.new(n_scuff.outputs["Fac"], r_map.inputs["Value"])
            fnt.links.new(r_map.outputs["Result"], fbsdf.inputs["Roughness"])
            _set_input(fbsdf, "Specular IOR Level", 0.45)

            # Fine troweled concrete bump
            n_bump = fnt.nodes.new("ShaderNodeTexNoise")
            n_bump.location = (-500, -440)
            n_bump.inputs["Scale"].default_value = 45.0
            n_bump.inputs["Detail"].default_value = 8.0
            fnt.links.new(ftc.outputs["Object"], n_bump.inputs["Vector"])
            fbump = fnt.nodes.new("ShaderNodeBump")
            fbump.location = (20, -340)
            fbump.inputs["Strength"].default_value = 0.045
            fbump.inputs["Distance"].default_value = 0.0005
            fnt.links.new(n_bump.outputs["Fac"], fbump.inputs["Height"])
            fnt.links.new(fbump.outputs["Normal"], fbsdf.inputs["Normal"])
            floor.data.materials.append(fmat)
        created.append(floor)

    # 4 physical rectangular studio area softboxes (scaled by 0.78 when HDRI is active)
    light_scale = 0.78 if has_hdri else 1.0
    center_tgt = Vector((cx, cy, z_min + 0.38 * (vmax[2] - z_min)))
    light_specs = [
        ("KeySoftbox", (cx + span * 1.90, cy - span * 0.85, z_min + span * 1.85), (2.4, 1.7), 72.0 * light_scale * (span ** 2), (1.00, 0.96, 0.91)),
        ("FillStrip", (cx - span * 1.95, cy - span * 1.15, z_min + span * 0.95), (1.6, 2.8), 20.0 * light_scale * (span ** 2), (0.76, 0.87, 1.00)),
        ("RimKicker", (cx - span * 0.65, cy + span * 1.90, z_min + span * 1.50), (3.2, 1.0), 56.0 * light_scale * (span ** 2), (0.94, 0.97, 1.00)),
        ("GalleryWash", (cx + span * 0.25, cy - span * 1.10, z_min + span * 2.35), (2.4, 1.8), 15.0 * light_scale * (span ** 2), (0.98, 0.98, 1.00)),
    ]
    if backdrop == "cinema_light" or backdrop == "transparent":
        light_specs[0] = ("KeySoftbox", light_specs[0][1], light_specs[0][2], light_specs[0][3] * 1.16, light_specs[0][4])
        light_specs[1] = ("FillStrip", light_specs[1][1], light_specs[1][2], light_specs[1][3] * 1.22, light_specs[1][4])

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

    # Subtle arena overhead spotlight raking across the hanging Winner Banner
    if vmax[2] > 0.9:
        sdata = bpy.data.lights.new(name="BannerSpot", type="SPOT")
        sdata.spot_size = math.radians(44.0)
        sdata.spot_blend = 0.68
        sdata.shadow_soft_size = 0.14
        sdata.energy = 42.0 * (span ** 2)
        sdata.color = (1.0, 0.97, 0.92)
        sobj = bpy.data.objects.new("BannerSpot", sdata)
        scene.collection.objects.link(sobj)
        sobj.location = Vector((vmin[0] * 0.25 + cx * 0.75 + 0.95, cy - 0.35, vmax[2] + 1.25))
        spot_tgt = Vector((vmin[0] * 0.65 + cx * 0.35, vmax[1] * 0.60, vmax[2] * 0.70))
        sobj.rotation_euler = (spot_tgt - sobj.location).to_track_quat("-Z", "Y").to_euler()
        sobj.visible_camera = False
        created.append(sobj)

    return created


def _setup_compositor(
    scene: Any,
    backdrop: str,
    width: int,
    height: int,
    enabled: bool = True,
) -> None:
    import bpy

    if not enabled or backdrop == "transparent":
        scene.compositing_node_group = None
        return

    old = bpy.data.node_groups.get("CinemaComp")
    if old is not None:
        bpy.data.node_groups.remove(old)

    ng = bpy.data.node_groups.new("CinemaComp", "CompositorNodeTree")
    ng.interface.new_socket("Image", in_out="OUTPUT", socket_type="NodeSocketColor")
    scene.compositing_node_group = ng

    rl = ng.nodes.new("CompositorNodeRLayers")
    rl.location = (-600, 0)

    glare = ng.nodes.new("CompositorNodeGlare")
    glare.location = (-320, 0)
    glare.inputs["Type"].default_value = "Fog Glow"
    glare.inputs["Quality"].default_value = "High"
    glare.inputs["Threshold"].default_value = 1.30
    glare.inputs["Strength"].default_value = 0.15
    glare.inputs["Size"].default_value = 0.62

    lens = ng.nodes.new("CompositorNodeLensdist")
    lens.location = (-40, 0)
    lens.inputs["Type"].default_value = "Radial"
    lens.inputs["Distortion"].default_value = -0.003
    lens.inputs["Dispersion"].default_value = 0.0022
    lens.inputs["Fit"].default_value = True

    out = ng.nodes.new("NodeGroupOutput")
    out.location = (560, 0)

    ng.links.new(rl.outputs["Image"], glare.inputs["Image"])
    ng.links.new(glare.outputs["Image"], lens.inputs["Image"])

    if backdrop == "cinema_dark":
        mask = ng.nodes.new("CompositorNodeEllipseMask")
        mask.location = (-320, -280)
        sz_sock = mask.inputs["Size"]
        sz_sock.default_value = (0.82, 0.82) if len(sz_sock.default_value) == 2 else (0.82, 0.82, 0.0)

        blur = ng.nodes.new("CompositorNodeBlur")
        blur.location = (-40, -280)
        blur.inputs["Type"].default_value = "Fast Gaussian"
        bx = max(8.0, float(int(width * 0.14)))
        by = max(8.0, float(int(height * 0.14)))
        bsz = blur.inputs["Size"]
        bsz.default_value = (bx, by) if len(bsz.default_value) == 2 else (bx, by, 0.0)

        mix = ng.nodes.new("ShaderNodeMix")
        mix.data_type = "RGBA"
        mix.blend_type = "MULTIPLY"
        mix.location = (260, 0)
        fac_in = next(i for i in mix.inputs if i.name == "Factor" and i.type == "VALUE")
        rgba_ins = [i for i in mix.inputs if i.type == "RGBA"]
        rgba_out = next(o for o in mix.outputs if o.type == "RGBA")
        fac_in.default_value = 0.28

        ng.links.new(mask.outputs["Mask"], blur.inputs["Image"])
        ng.links.new(lens.outputs["Image"], rgba_ins[0])
        ng.links.new(blur.outputs["Image"], rgba_ins[1])
        ng.links.new(rgba_out, out.inputs[0])
    else:
        ng.links.new(lens.outputs["Image"], out.inputs[0])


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

    # Optional exact focus point [fx, fy, fz] in mm for portrait DoF
    focus_pt = view.get("focus_point")
    if cam_data.dof.use_dof and focus_pt is not None:
        if isinstance(focus_pt, str):
            fp = [float(x) for x in focus_pt.split(",")]
        else:
            fp = [float(x) for x in focus_pt]
        if len(fp) == 3:
            cam_loc = cam_obj.matrix_world.translation
            fp_vec = Vector((fp[0] * 0.001, fp[1] * 0.001, fp[2] * 0.001))
            cam_data.dof.focus_distance = (fp_vec - cam_loc).length


def _add_decals(decals: list[dict[str, Any]]) -> list[Any]:
    """Attach planar laminated vinyl/printed decal quads with alpha cutout and matte backing."""
    import bpy
    from mathutils import Vector

    created: list[Any] = []
    if not decals:
        return created
    scene = bpy.context.scene

    for idx, spec in enumerate(decals):
        img_raw = str(spec.get("image", "")).strip()
        if not img_raw:
            continue
        img_path = Path(img_raw)
        if not img_path.is_file():
            continue

        img = bpy.data.images.load(str(img_path), check_existing=True)
        try:
            img.alpha_mode = "STRAIGHT"
        except Exception:
            pass
        iw, ih = img.size[0], img.size[1]
        aspect = (float(iw) / float(ih)) if (iw > 0 and ih > 0) else 1.0

        w_mm = spec.get("width_mm")
        h_mm = spec.get("height_mm")
        if w_mm is not None and h_mm is not None:
            w_m = float(w_mm) * 0.001
            h_m = float(h_mm) * 0.001
        elif h_mm is not None:
            h_m = float(h_mm) * 0.001
            w_m = h_m * aspect
        elif w_mm is not None:
            w_m = float(w_mm) * 0.001
            h_m = w_m / max(aspect, 1e-6)
        else:
            h_m = 0.30
            w_m = h_m * aspect

        orig_mm = spec.get("origin", [0.0, 0.0, 0.0])
        u_raw = spec.get("u_axis", [0.0, 1.0, 0.0])
        v_raw = spec.get("v_axis", [0.0, 0.0, 1.0])
        orig = Vector((float(orig_mm[0]) * 0.001, float(orig_mm[1]) * 0.001, float(orig_mm[2]) * 0.001))
        u_vec = Vector((float(u_raw[0]), float(u_raw[1]), float(u_raw[2]))).normalized()
        v_vec = Vector((float(v_raw[0]), float(v_raw[1]), float(v_raw[2]))).normalized()

        v0 = orig
        v1 = orig + u_vec * w_m
        v2 = orig + u_vec * w_m + v_vec * h_m
        v3 = orig + v_vec * h_m

        name = str(spec.get("name", f"Decal_{idx}"))
        mesh = bpy.data.meshes.new(f"mesh_{name}")
        mesh.from_pydata([tuple(v0), tuple(v1), tuple(v2), tuple(v3)], [], [[0, 1, 2, 3]])
        mesh.update()

        uv_layer = mesh.uv_layers.new(name="UVMap")
        uv_coords = [(0.0, 0.0), (1.0, 0.0), (1.0, 1.0), (0.0, 1.0)]
        for li in range(4):
            uv_layer.data[li].uv = uv_coords[li]

        mat = bpy.data.materials.new(name=f"mat_{name}")
        mat.use_nodes = True
        nt = mat.node_tree
        nt.nodes.clear()

        out = nt.nodes.new("ShaderNodeOutputMaterial")
        out.location = (760, 0)

        tex_coord = nt.nodes.new("ShaderNodeTexCoord")
        tex_coord.location = (-780, 0)

        img_node = nt.nodes.new("ShaderNodeTexImage")
        img_node.location = (-500, 120)
        img_node.image = img
        img_node.extension = "CLIP"
        nt.links.new(tex_coord.outputs["UV"], img_node.inputs["Vector"])

        bsdf_front = nt.nodes.new("ShaderNodeBsdfPrincipled")
        bsdf_front.location = (-120, 220)
        nt.links.new(img_node.outputs["Color"], bsdf_front.inputs["Base Color"])
        _set_input(bsdf_front, "Metallic", 0.0)
        _set_input(bsdf_front, "Roughness", float(spec.get("roughness", 0.28)))
        _set_input(bsdf_front, "Specular IOR Level", 0.45)
        _set_input(bsdf_front, "Coat Weight", float(spec.get("coat_weight", 0.22)))
        _set_input(bsdf_front, "Coat Roughness", 0.14)

        noise = nt.nodes.new("ShaderNodeTexNoise")
        noise.location = (-500, -140)
        noise.inputs["Scale"].default_value = 800.0
        noise.inputs["Detail"].default_value = 3.0
        nt.links.new(tex_coord.outputs["Object"], noise.inputs["Vector"])
        bump = nt.nodes.new("ShaderNodeBump")
        bump.location = (-300, -140)
        bump.inputs["Strength"].default_value = 0.015
        bump.inputs["Distance"].default_value = 0.0001
        nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
        nt.links.new(bump.outputs["Normal"], bsdf_front.inputs["Normal"])

        if bool(spec.get("double_sided", False)):
            side_shader = bsdf_front.outputs["BSDF"]
        else:
            bsdf_back = nt.nodes.new("ShaderNodeBsdfPrincipled")
            bsdf_back.location = (-120, -180)
            _set_input(bsdf_back, "Base Color", (0.014, 0.014, 0.017, 1.0))
            _set_input(bsdf_back, "Metallic", 0.0)
            _set_input(bsdf_back, "Roughness", 0.65)
            _set_input(bsdf_back, "Specular IOR Level", 0.20)
            geo = nt.nodes.new("ShaderNodeNewGeometry")
            geo.location = (-120, 420)
            mix_side = nt.nodes.new("ShaderNodeMixShader")
            mix_side.location = (220, 60)
            nt.links.new(geo.outputs["Backfacing"], mix_side.inputs["Fac"])
            nt.links.new(bsdf_front.outputs["BSDF"], mix_side.inputs[1])
            nt.links.new(bsdf_back.outputs["BSDF"], mix_side.inputs[2])
            side_shader = mix_side.outputs["Shader"]

        # Clean alpha cutout (prevents white fringe from transparent RGB corners)
        alpha_map = nt.nodes.new("ShaderNodeMapRange")
        alpha_map.location = (220, 260)
        alpha_map.clamp = True
        alpha_map.inputs["From Min"].default_value = 0.25
        alpha_map.inputs["From Max"].default_value = 0.55
        alpha_map.inputs["To Min"].default_value = 0.0
        alpha_map.inputs["To Max"].default_value = 1.0
        nt.links.new(img_node.outputs["Alpha"], alpha_map.inputs["Value"])

        transp = nt.nodes.new("ShaderNodeBsdfTransparent")
        transp.location = (220, -140)
        mix_alpha = nt.nodes.new("ShaderNodeMixShader")
        mix_alpha.location = (520, 0)
        nt.links.new(alpha_map.outputs["Result"], mix_alpha.inputs["Fac"])
        nt.links.new(transp.outputs["BSDF"], mix_alpha.inputs[1])
        nt.links.new(side_shader, mix_alpha.inputs[2])
        nt.links.new(mix_alpha.outputs["Shader"], out.inputs["Surface"])

        mesh.materials.append(mat)
        obj = bpy.data.objects.new(name, mesh)
        scene.collection.objects.link(obj)
        created.append(obj)

    return created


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

        mesh.polygons.foreach_set("use_smooth", [True] * len(faces))
        if hasattr(mesh, "set_sharp_from_angle"):
            mesh.set_sharp_from_angle(angle=math.radians(30.0))

        mat = _build_cycles_material(mat_key)
        mesh.materials.append(mat)
        obj = bpy.data.objects.new(f"obj_{mat_key}", mesh)
        scene.collection.objects.link(obj)
        try:
            wn = obj.modifiers.new(name="WeightedNormal", type="WEIGHTED_NORMAL")
            wn.mode = "FACE_AREA"
            wn.weight = 100
            wn.keep_sharp = True
        except Exception:
            pass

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
        floor_style = str(view.get("floor_style", "studio_concrete")).lower()
        hdri_name = str(view.get("hdri_name", ""))
        hdri_rotation_deg = float(view.get("hdri_rotation_deg", 35.0))
        hdri_strength = view.get("hdri_strength")
        stage_objs = _setup_studio_stage(
            backdrop,
            vmin,
            vmax,
            floor_shadow,
            floor_style=floor_style,
            hdri_name=hdri_name,
            hdri_rotation_deg=hdri_rotation_deg,
            hdri_strength=hdri_strength,
        )
        decals = view.get("decals") if "decals" in view else (job.get("decals") or [])
        if decals:
            stage_objs.extend(_add_decals(decals))
        _set_openscad_camera(view)

        scene.render.resolution_x = int(view.get("width", 1920))
        scene.render.resolution_y = int(view.get("height", 1080))
        scene.render.resolution_percentage = 100
        scene.cycles.samples = int(view.get("samples", 192))
        scene.render.image_settings.color_mode = "RGBA" if backdrop == "transparent" else "RGB"
        scene.render.filepath = str(view["output"])
        postprocess = bool(view.get("postprocess", True))
        _setup_compositor(
            scene,
            backdrop,
            scene.render.resolution_x,
            scene.render.resolution_y,
            enabled=postprocess,
        )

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
    ap.add_argument("--decals-json", default="", help="Optional JSON list or @file.json of decals")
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

    decals: list[dict[str, Any]] | None = None
    dj = ns.decals_json.strip()
    if dj:
        decals = json.loads(Path(dj[1:]).read_text(encoding="utf-8-sig")) if dj.startswith("@") else json.loads(dj)

    res = render_cinema(
        scad_path=ns.scad,
        views=views,
        params=params,
        decals=decals,
        cache_dir=ns.cache_dir or None,
    )
    print(json.dumps(res, indent=2))
    return 0 if res.get("ok") else 1


if __name__ == "__main__":
    raise SystemExit(_main())
