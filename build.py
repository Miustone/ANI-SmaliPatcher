#!/usr/bin/env python3
"""
Local packager for ANI-SmaliPatcher.zip.
Fetches AROMA-Next-Installer (ANI) binaries, UI assets & Magisk dispatcher from
Miustone/AROMA-Next-Installer releases (cached in .aroma-cache/ or supplied via
--aroma-zip for offline builds), overlays ./module (incl. engine.jar & custom
magisk-installer) on top, and enforces Unix 0755/0644 permissions & LF line endings.

In GitHub Actions, CI uses Miustone/aroma-next-action@v1 directly.
"""

import argparse
import json
import os
import re
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent
MODULE_DIR = ROOT / "module"
CACHE_DIR = ROOT / ".aroma-cache"

UPSTREAM_REPO = "Miustone/AROMA-Next-Installer"
ASSET_NAME = "AROMA-Next-Magisk-Template.zip"

TEXT_EXTENSIONS = {".sh", ".prop", ".lang", ".edify", ".txt", ".conf", ".rc"}
TEXT_NAMES = {
    "aroma-config",
    "updater-script",
    "update-binary",
    "magisk-installer",
    "customize.sh",
    "module.prop",
}
EXEC_NAMES = {
    "update-binary",
    "magisk-installer",
    "aroma_installer-arm64",
    "aroma_installer-arm32",
    "aroma_installer-x86_64",
    "smalipatcher-native-arm64",
    "smalipatcher-native-arm32",
}
MAGISK_TEMPLATE_SCRIPTS = {
    "META-INF/com/google/android/update-binary",
    "META-INF/com/google/android/magisk-installer",
    "META-INF/com/google/android/aroma-mod-lib.sh",
    "META-INF/com/google/android/updater-script",
}


def read_version() -> str:
    prop = (MODULE_DIR / "module.prop").read_text(encoding="utf-8")
    m = re.search(r"^version=(.+)$", prop, re.MULTILINE)
    return m.group(1).strip() if m else "v1.0-RC1"


def is_text_file(rel: str) -> bool:
    p = Path(rel)
    return p.suffix.lower() in TEXT_EXTENSIONS or p.name in TEXT_NAMES


def file_mode(rel: str) -> int:
    p = Path(rel)
    if p.name in EXEC_NAMES or p.suffix.lower() == ".sh":
        return 0o755
    return 0o644


def maybe_lf(rel: str, data: bytes) -> bytes:
    if is_text_file(rel):
        return data.replace(b"\r\n", b"\n").replace(b"\r", b"\n")
    return data


def gh_request(url: str) -> bytes:
    req = urllib.request.Request(url, headers={"User-Agent": "ANI-SmaliPatcher-packager/1.0"})
    token = os.environ.get("GITHUB_TOKEN", "").strip()
    if token:
        req.add_header("Authorization", f"Bearer {token}")
    with urllib.request.urlopen(req, timeout=60) as resp:
        return resp.read()


def resolve_aroma_zip(version: str, local_zip: str) -> tuple[Path, str]:
    if local_zip:
        p = Path(local_zip).resolve()
        if not p.is_file():
            raise SystemExit(f"Local ANI ZIP not found: {p}")
        return p, f"local:{p.name}"

    if version.lower() == "latest":
        api_url = f"https://api.github.com/repos/{UPSTREAM_REPO}/releases/latest"
    else:
        api_url = f"https://api.github.com/repos/{UPSTREAM_REPO}/releases/tags/{version}"

    meta = json.loads(gh_request(api_url).decode("utf-8"))
    tag = meta.get("tag_name", version)
    CACHE_DIR.mkdir(parents=True, exist_ok=True)
    cached = CACHE_DIR / f"{tag}-{ASSET_NAME}"
    if cached.is_file():
        return cached, tag

    dl_url = None
    for a in meta.get("assets", []):
        if a.get("name") == ASSET_NAME:
            dl_url = a.get("browser_download_url")
            break
    if not dl_url:
        raise SystemExit(f"Asset '{ASSET_NAME}' not found in {UPSTREAM_REPO} release '{tag}'")

    print(f"[ani] Downloading {ASSET_NAME} ({tag}) -> {cached.relative_to(ROOT)} ...")
    cached.write_bytes(gh_request(dl_url))
    return cached, tag


def should_include_from_ani(arc: str, archs: set[str]) -> bool:
    if arc.startswith("META-INF/com/google/android/bin/aroma_installer-"):
        return arc.rsplit("-", 1)[-1] in archs
    if arc.startswith("META-INF/com/google/android/aroma/"):
        return not arc.endswith((".edify", "changelog.txt"))
    return arc in MAGISK_TEMPLATE_SCRIPTS


def build(out_zip: Path, version: str = "latest", local_zip: str = "", archs: set[str] | None = None) -> Path:
    if archs is None:
        archs = {"arm64", "arm32"}

    ani_zip, resolved_tag = resolve_aroma_zip(version, local_zip)
    entries: dict[str, tuple[bytes, int]] = {}

    with zipfile.ZipFile(ani_zip, "r") as zf:
        for info in zf.infolist():
            if info.is_dir():
                continue
            arc = info.filename
            if should_include_from_ani(arc, archs):
                entries[arc] = (maybe_lf(arc, zf.read(info)), file_mode(arc))

    files = sorted(p for p in MODULE_DIR.rglob("*") if p.is_file())
    if not files:
        raise SystemExit(f"No files found in {MODULE_DIR}")

    for f in files:
        rel = f.relative_to(MODULE_DIR).as_posix()
        entries[rel] = (maybe_lf(rel, f.read_bytes()), file_mode(rel))

    out_zip.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(out_zip, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zf:
        for rel in sorted(entries.keys()):
            data, mode = entries[rel]
            zi = zipfile.ZipInfo(rel)
            zi.create_system = 3  # Unix
            zi.external_attr = (0o100000 | mode) << 16
            zf.writestr(zi, data, compress_type=zipfile.ZIP_DEFLATED)

    print(f"[ok] Built {out_zip} ({out_zip.stat().st_size:,} bytes, {len(entries)} entries, ANI {resolved_tag})")
    return out_zip


def main() -> None:
    ver = read_version()
    ap = argparse.ArgumentParser(description="Build ANI-SmaliPatcher flashable ZIP")
    ap.add_argument("-o", "--output", type=Path, default=ROOT / "dist" / f"ANI-SmaliPatcher-{ver}.zip")
    ap.add_argument("--aroma-version", default="latest")
    ap.add_argument("--aroma-zip", default="")
    ap.add_argument("--architectures", default="arm64,arm32")
    args = ap.parse_args()
    archs = {a.strip() for a in args.architectures.split(",") if a.strip()}
    build(args.output, version=args.aroma_version, local_zip=args.aroma_zip, archs=archs)


if __name__ == "__main__":
    main()
