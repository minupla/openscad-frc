#!/usr/bin/env python3
"""Validate and package antigravity-plugin/openscad-frc/ into a distributable ZIP + SHA-256."""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import sys
import zipfile


ALLOWED_MANIFEST_KEYS = {
    "name",
    "displayName",
    "description",
    "logo",
    "suggestedPrompts",
    "version",
    "author",
    "homepage",
    "repository",
    "disabled",
}

REQUIRED_PLUGIN_FILES = [
    "plugin.json",
    "README.md",
    "mcp_config.json",
    "rules/AGENTS.md",
    "server/openscad_mcp_launcher.py",
    "server/cinema_cycles_renderer.py",
    "skills/openscad-frc/SKILL.md",
]


def validate_plugin(plugin_dir: Path) -> tuple[str, str]:
    manifest_path = plugin_dir / "plugin.json"
    if not manifest_path.is_file():
        raise ValueError(f"Missing plugin.json in {plugin_dir}")

    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    unknown = set(manifest.keys()) - ALLOWED_MANIFEST_KEYS
    if unknown:
        raise ValueError(f"Unsupported top-level keys in plugin.json: {sorted(unknown)}")

    name = manifest.get("name", "")
    version = manifest.get("version", "")
    if not name or not version:
        raise ValueError("plugin.json must define both 'name' and 'version'")

    prompts = manifest.get("suggestedPrompts", [])
    if not isinstance(prompts, list) or len(prompts) > 3:
        raise ValueError("suggestedPrompts must be a list of at most 3 items")

    logo = manifest.get("logo", "")
    if logo:
        logo_path = plugin_dir / logo
        if not logo_path.is_file():
            raise ValueError(f"Manifest logo not found: {logo_path}")

    for rel in REQUIRED_PLUGIN_FILES:
        if not (plugin_dir / rel).is_file():
            raise ValueError(f"Missing required plugin file: {plugin_dir / rel}")

    return name, version


def package_plugin(repo_dir: Path, out_dir: Path) -> Path:
    plugin_dir = repo_dir / "antigravity-plugin" / "openscad-frc"
    name, version = validate_plugin(plugin_dir)

    out_dir.mkdir(parents=True, exist_ok=True)
    zip_path = out_dir / f"{name}-antigravity-plugin-v{version}.zip"

    with zipfile.ZipFile(zip_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for path in sorted(plugin_dir.rglob("*")):
            if not path.is_file():
                continue
            if "__pycache__" in path.parts or path.suffix == ".pyc":
                continue
            rel = path.relative_to(plugin_dir).as_posix()
            zf.write(path, f"{name}/{rel}")

    sha = hashlib.sha256(zip_path.read_bytes()).hexdigest()
    sha_path = zip_path.with_name(zip_path.name + ".sha256")
    sha_path.write_text(f"{sha}  {zip_path.name}\n", encoding="utf-8")

    print(f"Packaged plugin: {zip_path} ({zip_path.stat().st_size} bytes)")
    print(f"SHA-256: {sha}")
    return zip_path


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-dir", type=Path, default=Path(__file__).resolve().parent.parent)
    parser.add_argument("--out-dir", type=Path, default=Path("dist"))
    args = parser.parse_args()
    package_plugin(args.repo_dir.resolve(), args.out_dir.resolve())
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
