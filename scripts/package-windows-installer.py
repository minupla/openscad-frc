#!/usr/bin/env python3
"""Build (and optionally smoke-test) the Windows x86_64 NSIS installer for OpenSCAD FRC."""

from __future__ import annotations

import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile


def _default_version(repo_dir: Path) -> str:
    manifest = repo_dir / "antigravity-plugin" / "openscad-frc" / "plugin.json"
    if manifest.is_file():
        data = json.loads(manifest.read_text(encoding="utf-8"))
        if data.get("version"):
            return str(data["version"])
    return "1.0.0"


def _normalize_vi_version(version: str) -> str:
    nums = [int(n) for n in re.findall(r"\d+", version)[:4]]
    while len(nums) < 4:
        nums.append(0)
    return ".".join(str(n) for n in nums[:4])


def _nsis_env() -> dict[str, str]:
    env = os.environ.copy()
    # Prevent MSYS2 shells from rewriting NSIS /V3, /D..., /S, /PORTABLE_SMOKE flags
    env["MSYS2_ARG_CONV_EXCL"] = "*"
    return env


def _find_makensis(explicit: Path | None, msys_root: Path) -> Path:
    if explicit is not None:
        if not explicit.is_file():
            raise FileNotFoundError(f"makensis not found at {explicit}")
        return explicit

    env_val = os.environ.get("MAKENSIS", "").strip()
    if env_val and Path(env_val).is_file():
        return Path(env_val)

    candidates: list[Path] = [msys_root / "bin" / "makensis.exe"]
    runner_temp = os.environ.get("RUNNER_TEMP", "").strip()
    if runner_temp:
        candidates.append(Path(runner_temp) / "msys64" / "ucrt64" / "bin" / "makensis.exe")

    for candidate in candidates:
        if candidate.is_file():
            return candidate

    found = shutil.which("makensis")
    if found:
        return Path(found)

    fallback_candidates = [
        Path(r"C:\msys64\ucrt64\bin\makensis.exe"),
        Path(r"C:\Program Files (x86)\NSIS\makensis.exe"),
        Path(r"C:\Program Files\NSIS\makensis.exe"),
    ]
    for candidate in fallback_candidates:
        if candidate.is_file():
            return candidate

    raise FileNotFoundError(
        "Could not locate makensis.exe. Install mingw-w64-ucrt-x86_64-nsis or pass --makensis."
    )


def _load_portable_helpers(repo_dir: Path):
    helper_path = repo_dir / "scripts" / "package-windows-portable.py"
    spec = importlib.util.spec_from_file_location("package_windows_portable", helper_path)
    if spec is None or spec.loader is None:
        raise RuntimeError(f"Failed to load {helper_path}")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module.stage_windows_bundle, module.resolve_msys_root


def _run_smoke_test(installer_exe: Path) -> None:
    print(f"Running isolated smoke test on {installer_exe}...")
    with tempfile.TemporaryDirectory(prefix="openscad_frc_nsis_smoke_") as tmp:
        temp_root = Path(tmp)
        smoke_dir = temp_root / "OpenSCAD-FRC-Smoke"

        # NSIS requires /D= to be the last argument and unquoted
        install_cmd = [str(installer_exe), "/S", "/PORTABLE_SMOKE", f"/D={smoke_dir}"]
        res = subprocess.run(install_cmd, env=_nsis_env(), check=False)
        if res.returncode != 0:
            raise RuntimeError(f"Silent install failed with exit code {res.returncode}")

        expected_files = [
            smoke_dir / "openscad.exe",
            smoke_dir / "Uninstall.exe",
            smoke_dir / "libraries" / "frc" / "all.scad",
            smoke_dir / "antigravity-plugin" / "openscad-frc" / "plugin.json",
        ]
        missing = [str(p) for p in expected_files if not p.is_file()]
        if missing:
            raise RuntimeError(f"Missing expected installed files: {missing}")

        # Verify self-contained DLL & Qt6 plugin closure with a stripped PATH
        clean_env = os.environ.copy()
        clean_env["PATH"] = r"C:\Windows\System32;C:\Windows"
        installed_exe = smoke_dir / "openscad.exe"

        ver_res = subprocess.run(
            [str(installed_exe), "--version"],
            env=clean_env,
            capture_output=True,
            text=True,
            check=False,
        )
        if ver_res.returncode != 0:
            raise RuntimeError(
                f"Installed openscad.exe --version failed ({ver_res.returncode}): "
                f"{ver_res.stdout}\n{ver_res.stderr}"
            )
        print(f"  --version output: {(ver_res.stdout + ver_res.stderr).strip()}")

        smoke_scad = temp_root / "smoke.scad"
        smoke_stl = temp_root / "smoke.stl"
        smoke_scad.write_text(
            "include <frc/all.scad>\nfrc_motor_kraken_x60();\n",
            encoding="utf-8",
        )
        stl_res = subprocess.run(
            [
                str(installed_exe),
                "--backend=Manifold",
                "--enable=part",
                "--export-format=binstl",
                "-o",
                str(smoke_stl),
                str(smoke_scad),
            ],
            env=clean_env,
            capture_output=True,
            text=True,
            check=False,
        )
        if stl_res.returncode != 0 or not smoke_stl.is_file() or smoke_stl.stat().st_size <= 84:
            raise RuntimeError(
                f"Manifold FRC COTS render failed ({stl_res.returncode}): "
                f"{stl_res.stdout}\n{stl_res.stderr}"
            )
        print(f"  Manifold smoke STL: {smoke_stl.stat().st_size} bytes")

        # _?= makes Uninstall.exe run synchronously in foreground
        uninstall_cmd = [
            str(smoke_dir / "Uninstall.exe"),
            "/S",
            "/PORTABLE_SMOKE",
            f"_?={smoke_dir}",
        ]
        un_res = subprocess.run(uninstall_cmd, env=_nsis_env(), check=False)
        if un_res.returncode != 0:
            raise RuntimeError(f"Silent uninstall failed with exit code {un_res.returncode}")

        leftover_exe = smoke_dir / "openscad.exe"
        if leftover_exe.exists():
            raise RuntimeError(f"Uninstall left behind {leftover_exe}")
        print("  Silent install, clean-PATH FRC render, and silent uninstall PASSED.")


def build_installer(
    repo_dir: Path,
    msys_root: Path,
    out_dir: Path,
    build_dir: Path | None,
    stage_dir: Path | None,
    makensis_arg: Path | None,
    version: str | None,
    strip_binaries: bool,
    smoke_test: bool,
) -> Path:
    ver = version or _default_version(repo_dir)
    vi_ver = _normalize_vi_version(ver)
    stage_windows_bundle, _ = _load_portable_helpers(repo_dir)
    makensis = _find_makensis(makensis_arg, msys_root)

    if stage_dir is not None and stage_dir.is_dir():
        effective_stage = stage_dir
        print(f"Reusing staged bundle: {effective_stage}")
    elif build_dir is not None:
        effective_stage, dll_count = stage_windows_bundle(
            build_dir,
            repo_dir,
            msys_root,
            out_dir,
            strip_binaries=strip_binaries,
        )
        print(f"Staged {dll_count} DLLs into {effective_stage}")
    else:
        default_stage = out_dir / "OpenSCAD-FRC"
        if default_stage.is_dir():
            effective_stage = default_stage
            print(f"Reusing staged bundle: {effective_stage}")
        else:
            raise ValueError("Provide --stage-dir (existing) or --build-dir to stage files.")

    qwindows = effective_stage / "plugins" / "platforms" / "qwindows.dll"
    if not qwindows.is_file():
        raise RuntimeError(
            f"Staged bundle is incomplete (missing {qwindows}) — re-run staging with a valid --msys-root."
        )

    nsi_script = repo_dir / "cmake" / "nsis" / "openscad-frc-installer.nsi"
    if not nsi_script.is_file():
        raise FileNotFoundError(f"NSIS script not found: {nsi_script}")

    out_dir.mkdir(parents=True, exist_ok=True)
    installer_exe = out_dir / f"OpenSCAD-FRC-v{ver}-windows-x86_64-Installer.exe"
    if installer_exe.exists():
        installer_exe.unlink()

    cmd = [
        str(makensis),
        "/V3",
        f"/DVERSION={ver}",
        f"/DVI_VERSION={vi_ver}",
        f"/DSTAGE_DIR={effective_stage}",
        f"/DOUT_FILE={installer_exe}",
        f"/DREPO_DIR={repo_dir}",
        str(nsi_script),
    ]
    print(f"Running: {' '.join(cmd)}")
    subprocess.run(cmd, env=_nsis_env(), check=True)

    if not installer_exe.is_file():
        raise RuntimeError(f"Expected installer not created: {installer_exe}")

    sha = hashlib.sha256(installer_exe.read_bytes()).hexdigest()
    sha_path = installer_exe.with_name(installer_exe.name + ".sha256")
    sha_path.write_text(f"{sha}  {installer_exe.name}\n", encoding="utf-8")

    size_mib = installer_exe.stat().st_size / (1024 * 1024)
    print(
        f"Packaged installer: {installer_exe} "
        f"({installer_exe.stat().st_size} bytes, {size_mib:.2f} MiB)"
    )
    print(f"SHA-256: {sha}")

    if smoke_test:
        _run_smoke_test(installer_exe)

    return installer_exe


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=None)
    parser.add_argument("--stage-dir", type=Path, default=None)
    parser.add_argument("--repo-dir", type=Path, default=Path(__file__).resolve().parent.parent)
    parser.add_argument("--msys-root", type=Path, default=None)
    parser.add_argument("--makensis", type=Path, default=None)
    parser.add_argument("--version", type=str, default=None)
    parser.add_argument("--out-dir", type=Path, default=Path("dist"))
    parser.add_argument("--no-strip", action="store_true", help="Do not strip staged binaries")
    parser.add_argument(
        "--smoke-test",
        action="store_true",
        help="Run silent install, clean-PATH FRC render, and silent uninstall test",
    )
    args = parser.parse_args()
    repo_dir = args.repo_dir.resolve()
    _, resolve_msys_root = _load_portable_helpers(repo_dir)
    msys_root = resolve_msys_root(args.msys_root)
    build_installer(
        repo_dir=repo_dir,
        msys_root=msys_root,
        out_dir=args.out_dir.resolve(),
        build_dir=args.build_dir.resolve() if args.build_dir else None,
        stage_dir=args.stage_dir.resolve() if args.stage_dir else None,
        makensis_arg=args.makensis.resolve() if args.makensis else None,
        version=args.version,
        strip_binaries=not args.no_strip,
        smoke_test=args.smoke_test,
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
