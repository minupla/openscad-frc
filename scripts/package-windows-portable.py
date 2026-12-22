#!/usr/bin/env python3
"""Bundle a standalone portable Windows OpenSCAD FRC archive + SHA-256 checksum."""

from __future__ import annotations

import argparse
from collections import deque
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import zipfile


def _read_pe_imports(pe_path: Path) -> list[str]:
    """Extract imported DLL names from a PE32 or PE32+ image via its import table."""
    data = pe_path.read_bytes()
    if len(data) < 0x40 or data[:2] != b"MZ":
        return []
    pe_off = struct.unpack_from("<I", data, 0x3C)[0]
    if pe_off + 24 > len(data) or data[pe_off : pe_off + 4] != b"PE\x00\x00":
        return []

    _, num_sections, _, _, _, opt_size, _ = struct.unpack_from("<HHIIIHH", data, pe_off + 4)
    opt_off = pe_off + 24
    magic = struct.unpack_from("<H", data, opt_off)[0]
    if magic == 0x20B:  # PE32+
        dd_off = opt_off + 112
    elif magic == 0x10B:  # PE32
        dd_off = opt_off + 96
    else:
        return []

    if dd_off + 16 > len(data):
        return []
    imp_rva, imp_size = struct.unpack_from("<II", data, dd_off + 8)
    if imp_rva == 0 or imp_size == 0:
        return []

    sec_off = opt_off + opt_size
    sections: list[tuple[int, int, int]] = []
    for i in range(num_sections):
        entry = sec_off + i * 40
        if entry + 40 > len(data):
            break
        vsize, vaddr, rsize, rptr = struct.unpack_from("<IIII", data, entry + 8)
        sections.append((vaddr, max(vsize, rsize), rptr))

    def rva_to_off(rva: int) -> int | None:
        for vaddr, span, rptr in sections:
            if vaddr <= rva < vaddr + span:
                off = rptr + (rva - vaddr)
                return off if 0 <= off < len(data) else None
        return None

    imp_off = rva_to_off(imp_rva)
    if imp_off is None:
        return []

    dlls: list[str] = []
    idx = 0
    while True:
        desc_off = imp_off + idx * 20
        if desc_off + 20 > len(data):
            break
        orig_first_thunk, _, _, name_rva, first_thunk = struct.unpack_from("<IIIII", data, desc_off)
        if orig_first_thunk == 0 and name_rva == 0 and first_thunk == 0:
            break
        name_off = rva_to_off(name_rva)
        if name_off is not None:
            end = data.find(b"\x00", name_off)
            if end != -1:
                dll = data[name_off:end].decode("ascii", errors="ignore").strip()
                if dll:
                    dlls.append(dll)
        idx += 1
    return dlls


def _build_bin_lookup(search_dirs: list[Path]) -> dict[str, Path]:
    lookup: dict[str, Path] = {}
    for sdir in search_dirs:
        if not sdir.is_dir():
            continue
        for p in sdir.iterdir():
            if p.is_file() and p.suffix.lower() == ".dll":
                lookup.setdefault(p.name.lower(), p)
    return lookup


def _default_version(repo_dir: Path) -> str:
    manifest = repo_dir / "antigravity-plugin" / "openscad-frc" / "plugin.json"
    if manifest.is_file():
        data = json.loads(manifest.read_text(encoding="utf-8"))
        if data.get("version"):
            return str(data["version"])
    return "1.0.0"


def resolve_msys_root(explicit: Path | None = None) -> Path:
    """Locate the MSYS2 UCRT64 prefix containing bin/."""
    if explicit is not None:
        resolved = explicit.resolve()
        if not (resolved / "bin").is_dir():
            raise FileNotFoundError(f"MSYS2 UCRT64 bin directory not found: {resolved / 'bin'}")
        return resolved

    probed: list[Path] = []

    def _add_env_prefix(val: str) -> None:
        val = val.strip()
        if not val:
            return
        if val.startswith("/") and shutil.which("cygpath"):
            res = subprocess.run(
                ["cygpath", "-w", val],
                capture_output=True,
                text=True,
                check=False,
            )
            if res.returncode == 0 and res.stdout.strip():
                probed.append(Path(res.stdout.strip()))
                return
        probed.append(Path(val))

    for env_key in ("MSYS_UCRT_ROOT", "MINGW_PREFIX"):
        if env_key in os.environ:
            _add_env_prefix(os.environ[env_key])

    runner_temp = os.environ.get("RUNNER_TEMP", "").strip()
    if runner_temp:
        probed.append(Path(runner_temp) / "msys64" / "ucrt64")

    for tool in ("makensis", "qmake6"):
        found = shutil.which(tool)
        if found:
            probed.append(Path(found).resolve().parent.parent)

    probed.extend([Path("C:/msys64/ucrt64"), Path("D:/msys64/ucrt64")])

    seen: set[str] = set()
    checked: list[str] = []
    for cand in probed:
        key = str(cand).lower()
        if key in seen:
            continue
        seen.add(key)
        checked.append(str(cand))
        if (cand / "bin").is_dir():
            return cand.resolve()

    raise FileNotFoundError(
        "Could not locate MSYS2 UCRT64 prefix (checked: " + ", ".join(checked) + "). Pass --msys-root."
    )


def _find_strip_tool(msys_root: Path) -> Path | None:
    candidate = msys_root / "bin" / "strip.exe"
    if candidate.is_file():
        return candidate
    found = shutil.which("strip")
    return Path(found) if found else None


def _strip_binary(binary_path: Path, strip_tool: Path) -> None:
    before = binary_path.stat().st_size
    subprocess.run(
        [str(strip_tool), "--strip-unneeded", str(binary_path)],
        check=True,
    )
    after = binary_path.stat().st_size
    print(f"Stripped {binary_path.name}: {before / (1024 * 1024):.1f} MiB -> {after / (1024 * 1024):.1f} MiB")


def stage_windows_bundle(
    build_dir: Path,
    repo_dir: Path,
    msys_root: Path,
    out_dir: Path,
    strip_binaries: bool = True,
) -> tuple[Path, int]:
    if not (msys_root / "bin").is_dir():
        raise FileNotFoundError(f"MSYS2 UCRT64 bin directory not found: {msys_root / 'bin'}")

    stage_root = out_dir / "OpenSCAD-FRC"
    if stage_root.exists():
        shutil.rmtree(stage_root)
    stage_root.mkdir(parents=True, exist_ok=True)

    exe_src = build_dir / "openscad.exe"
    if not exe_src.is_file():
        raise FileNotFoundError(f"openscad.exe not found in {build_dir}")
    shutil.copy2(exe_src, stage_root / "openscad.exe")

    com_src = build_dir / "openscad.com"
    if com_src.is_file():
        shutil.copy2(com_src, stage_root / "openscad.com")

    # Stage Qt6 plugins + qt.conf
    qt_plugins_src = msys_root / "share" / "qt6" / "plugins"
    qt_plugins_dst = stage_root / "plugins"
    plugin_roots_to_copy = ["platforms", "styles", "imageformats", "iconengines", "tls"]
    seeded_binaries: list[Path] = [stage_root / "openscad.exe"]

    for sub in plugin_roots_to_copy:
        sdir = qt_plugins_src / sub
        if not sdir.is_dir():
            continue
        ddir = qt_plugins_dst / sub
        ddir.mkdir(parents=True, exist_ok=True)
        for item in sdir.iterdir():
            if item.is_file() and item.suffix.lower() == ".dll":
                # Skip debug-suffixed DLLs if present
                if item.stem.endswith("d") and (sdir / f"{item.stem[:-1]}.dll").is_file():
                    continue
                target = ddir / item.name
                shutil.copy2(item, target)
                seeded_binaries.append(target)

    if not (qt_plugins_dst / "platforms" / "qwindows.dll").is_file():
        raise RuntimeError(
            f"Missing Qt6 qwindows.dll platform plugin under {qt_plugins_src} — verify --msys-root"
        )

    (stage_root / "qt.conf").write_text("[Paths]\nPlugins = plugins\n", encoding="utf-8")

    # Recursively resolve DLL imports from build_dir and msys_root/bin only (never System32)
    dll_lookup = _build_bin_lookup([build_dir, msys_root / "bin"])
    seen_files: set[Path] = {p.resolve() for p in seeded_binaries}
    copied_dll_names: set[str] = set()
    queue: deque[Path] = deque(seeded_binaries)

    while queue:
        cur = queue.popleft()
        for imp_name in _read_pe_imports(cur):
            key = imp_name.lower()
            src_dll = dll_lookup.get(key)
            if src_dll is None:
                continue
            dst_dll = stage_root / src_dll.name
            if key not in copied_dll_names:
                shutil.copy2(src_dll, dst_dll)
                copied_dll_names.add(key)
            resolved = dst_dll.resolve()
            if resolved not in seen_files:
                seen_files.add(resolved)
                queue.append(dst_dll)

    if not copied_dll_names:
        raise RuntimeError(
            f"Staged 0 runtime DLLs from {msys_root / 'bin'} — verify --msys-root"
        )

    # Strip debug symbols from staged copies only (never touch build_dir)
    if strip_binaries:
        strip_tool = _find_strip_tool(msys_root)
        if strip_tool is None:
            print("Warning: strip.exe not found; leaving staged binaries unstripped.")
        else:
            for bin_name in ("openscad.exe", "openscad.com"):
                staged_bin = stage_root / bin_name
                if staged_bin.is_file():
                    _strip_binary(staged_bin, strip_tool)

    # Copy runtime resource directories expected by PlatformUtils::lookupResourcesPath()
    for folder in ("libraries", "shaders", "color-schemes", "fonts", "templates"):
        sdir = repo_dir / folder
        if sdir.is_dir():
            shutil.copytree(sdir, stage_root / folder, dirs_exist_ok=True)

    # Copy icons used by desktop shortcuts and .scad file association
    icons_dst = stage_root / "icons"
    icons_src = repo_dir / "resources" / "icons"
    for ico_name in ("openscad.ico", "openscad_doc.ico"):
        ico_path = icons_src / ico_name
        if ico_path.is_file():
            icons_dst.mkdir(parents=True, exist_ok=True)
            shutil.copy2(ico_path, icons_dst / ico_name)

    # Copy FRC user guide
    guide_src = repo_dir / "doc" / "FRC_GUIDE.md"
    if guide_src.is_file():
        doc_dst = stage_root / "doc"
        doc_dst.mkdir(parents=True, exist_ok=True)
        shutil.copy2(guide_src, doc_dst / "FRC_GUIDE.md")

    # Copy official example categories containing example-dir.json
    examples_src = repo_dir / "examples"
    if examples_src.is_dir():
        examples_dst = stage_root / "examples"
        for cat_dir in sorted(examples_src.iterdir()):
            if cat_dir.is_dir() and (cat_dir / "example-dir.json").is_file():
                shutil.copytree(
                    cat_dir,
                    examples_dst / cat_dir.name,
                    ignore=shutil.ignore_patterns("__pycache__", "*.pyc"),
                    dirs_exist_ok=True,
                )

    plugin_src = repo_dir / "antigravity-plugin" / "openscad-frc"
    if plugin_src.is_dir():
        shutil.copytree(
            plugin_src,
            stage_root / "antigravity-plugin" / "openscad-frc",
            ignore=shutil.ignore_patterns("__pycache__", "*.pyc"),
            dirs_exist_ok=True,
        )

    for doc in ("COPYING", "README.md"):
        doc_path = repo_dir / doc
        if doc_path.is_file():
            shutil.copy2(doc_path, stage_root / doc)

    return stage_root, len(copied_dll_names)


def package_windows_portable(
    build_dir: Path,
    repo_dir: Path,
    msys_root: Path,
    out_dir: Path,
    version: str | None,
    strip_binaries: bool = True,
    skip_zip: bool = False,
) -> tuple[Path, Path | None]:
    ver = version or _default_version(repo_dir)
    stage_root, dll_count = stage_windows_bundle(
        build_dir,
        repo_dir,
        msys_root,
        out_dir,
        strip_binaries=strip_binaries,
    )

    if skip_zip:
        print(f"Staged {dll_count} DLLs into {stage_root} (skipped ZIP archive)")
        return stage_root, None

    out_dir.mkdir(parents=True, exist_ok=True)
    zip_path = out_dir / f"OpenSCAD-FRC-v{ver}-windows-x86_64.zip"
    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
        for path in sorted(stage_root.rglob("*")):
            if path.is_file():
                rel = path.relative_to(out_dir).as_posix()
                zf.write(path, rel)

    sha = hashlib.sha256(zip_path.read_bytes()).hexdigest()
    sha_path = zip_path.with_name(zip_path.name + ".sha256")
    sha_path.write_text(f"{sha}  {zip_path.name}\n", encoding="utf-8")

    print(
        f"Staged {dll_count} DLLs into {stage_root}; "
        f"packaged {zip_path} ({zip_path.stat().st_size} bytes)"
    )
    print(f"SHA-256: {sha}")
    return stage_root, zip_path


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, required=True)
    parser.add_argument("--repo-dir", type=Path, default=Path(__file__).resolve().parent.parent)
    parser.add_argument("--msys-root", type=Path, default=None)
    parser.add_argument("--version", type=str, default=None)
    parser.add_argument("--out-dir", type=Path, default=Path("dist"))
    parser.add_argument("--no-strip", action="store_true", help="Do not strip staged binaries")
    parser.add_argument("--skip-zip", action="store_true", help="Only populate staging directory")
    args = parser.parse_args()
    msys_root = resolve_msys_root(args.msys_root)
    package_windows_portable(
        args.build_dir.resolve(),
        args.repo_dir.resolve(),
        msys_root,
        args.out_dir.resolve(),
        args.version,
        strip_binaries=not args.no_strip,
        skip_zip=args.skip_zip,
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
