#!/usr/bin/env python3
"""
End-to-end verification suite for ANI-SmaliPatcher.
Tests:
  1. ZIP packaging (required entries, Unix 0755/0644 perms, LF line endings, ANI assets)
  2. Strict Edify syntax & C buffer-size checks on aroma-config
  3. POSIX /bin/sh syntax checks (`sh -n`) across every shell script inside the ZIP
  4. End-to-end mock Android 17 recovery probe + summary + Option 1 staging simulation
"""

import argparse
import os
import re
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
MODULE_DIR = ROOT / "module"


def default_zip_path() -> Path:
    prop = (MODULE_DIR / "module.prop").read_text(encoding="utf-8")
    m = re.search(r"^version=(.+)$", prop, re.MULTILINE)
    ver = m.group(1).strip() if m else "v1.0-RC1"
    return ROOT / "dist" / f"ANI-SmaliPatcher-{ver}.zip"


def find_posix_sh() -> tuple[list[str], str]:
    for cand in (
        r"C:\Program Files\Git\usr\bin\sh.exe",
        r"C:\Program Files\Git\bin\sh.exe",
        "/bin/sh",
    ):
        if Path(cand).exists():
            return ([cand, "-c"], "msys" if cand.endswith(".exe") else "posix")
    raise RuntimeError("No POSIX sh found")


SH_CMD, PATH_STYLE = find_posix_sh()


def to_sh_path(p: Path) -> str:
    s = str(p.resolve())
    if PATH_STYLE == "msys":
        return f"/{s[0].lower()}{s[2:].replace(chr(92), '/')}"
    return s


def run_sh(cmd: str) -> subprocess.CompletedProcess:
    env = None
    if PATH_STYLE == "msys":
        env = dict(os.environ)
        env["PATH"] = r"C:\Program Files\Git\usr\bin;C:\Program Files\Git\bin;" + env.get("PATH", "")
    return subprocess.run(SH_CMD + [cmd], capture_output=True, text=True, encoding="utf-8", errors="replace", env=env)


def verify_edify(text: str, name: str) -> None:
    assert "\r" not in text, f"{name}: contains CR!"
    assert len(text.encode("utf-8")) < 65536, f"{name}: exceeds MAX_FILE_GETPROP_SIZE"
    i, n = 0, len(text)
    in_str, depth = False, 0
    tokens = []
    cur = []
    while i < n:
        ch = text[i]
        if in_str:
            if ch == "\\" and i + 1 < n:
                cur.append(text[i + 1]); i += 2; continue
            if ch == '"':
                in_str = False; tokens.append(("STR", "".join(cur))); cur = []; i += 1; continue
            cur.append(ch); i += 1; continue
        if ch == "#":
            while i < n and text[i] != "\n":
                i += 1
            continue
        if ch == '"':
            in_str = True; cur = []; i += 1; continue
        if ch == "(":
            depth += 1; tokens.append(("(", "("))
        elif ch == ")":
            depth -= 1; assert depth >= 0, f"{name}: unmatched ')'"; tokens.append((")", ")"))
        elif ch in ",;+":
            tokens.append((ch, ch))
        elif not ch.isspace():
            j = i
            while j < n and (text[j].isalnum() or text[j] in "_:/.=!&|"):
                j += 1
            tokens.append(("ID", text[i:j]))
            i = j
            continue
        i += 1
    assert not in_str, f"{name}: unterminated string"
    assert depth == 0, f"{name}: unbalanced parens ({depth})"
    if_c = sum(1 for t, v in tokens if t == "ID" and v == "if")
    end_c = sum(1 for t, v in tokens if t == "ID" and v == "endif")
    assert if_c == end_c, f"{name}: if ({if_c}) != endif ({end_c})"


def test_zip(zip_path: Path, skip_build: bool) -> None:
    if skip_build:
        print(f"[1/4] Verifying pre-packaged ZIP: {zip_path.name} ...")
    else:
        print("[1/4] Building flashable ZIP via build.py...")
        res = subprocess.run([sys.executable, str(ROOT / "build.py"), "-o", str(zip_path)], check=True, capture_output=True, text=True)
        print(" ", res.stdout.strip())
    assert zip_path.is_file(), f"Missing ZIP: {zip_path}"

    with zipfile.ZipFile(zip_path, "r") as zf:
        names = set(zf.namelist())
        required = {
            "module.prop",
            "customize.sh",
            "lib.sh",
            "post-fs-data.sh",
            "service.sh",
            "action.sh",
            "repatch.sh",
            "applicable.sh",
            "uninstall.sh",
            "bin/engine.jar",
            "bin/smalipatcher-native-arm64",
            "bin/smalipatcher-native-arm32",
            "webroot/index.html",
            "META-INF/com/google/android/update-binary",
            "META-INF/com/google/android/updater-script",
            "META-INF/com/google/android/magisk-installer",
            "META-INF/com/google/android/aroma-mod-lib.sh",
            "META-INF/com/google/android/aroma-config",
            "META-INF/com/google/android/smali-probe.sh",
            "META-INF/com/google/android/smali-summary.sh",
            "META-INF/com/google/android/bin/aroma_installer-arm64",
            "META-INF/com/google/android/bin/aroma_installer-arm32",
            "META-INF/com/google/android/aroma/themes/amoled/theme.prop",
            "META-INF/com/google/android/aroma/ttf/GoogleSans-Regular.ttf",
        }
        missing = required - names
        assert not missing, f"Missing ZIP entries: {missing}"
        assert "META-INF/com/google/android/update-binary-installer" not in names
        for info in zf.infolist():
            p = Path(info.filename)
            mode = (info.external_attr >> 16) & 0o777
            if p.name in ("update-binary", "magisk-installer", "aroma_installer-arm64", "aroma_installer-arm32", "smalipatcher-native-arm64", "smalipatcher-native-arm32") or p.suffix == ".sh":
                assert mode == 0o755, f"{info.filename} mode={oct(mode)}, expected 0o755"
            if p.suffix in (".sh", ".prop", ".edify") or p.name in ("aroma-config", "update-binary", "magisk-installer", "customize.sh"):
                assert b"\r" not in zf.read(info.filename), f"CR found in {info.filename}"

    verify_edify((MODULE_DIR / "META-INF/com/google/android/aroma-config").read_text("utf-8"), "aroma-config")
    print(f"  [PASS] ZIP ({len(names)} entries), permissions, LF endings & aroma-config verified.")


def test_sh_syntax(zip_path: Path) -> None:
    print("[2/4] Checking POSIX sh syntax across all scripts in ZIP...")
    with tempfile.TemporaryDirectory(prefix="smali_sh_") as td:
        tmp = Path(td)
        scripts = []
        with zipfile.ZipFile(zip_path, "r") as zf:
            for info in zf.infolist():
                p = Path(info.filename)
                if p.suffix == ".sh" or p.name in ("update-binary", "magisk-installer"):
                    out = tmp / info.filename
                    out.parent.mkdir(parents=True, exist_ok=True)
                    out.write_bytes(zf.read(info.filename))
                    scripts.append(out)
        cmds = " && ".join(f'sh -n "{to_sh_path(s)}"' for s in scripts)
        res = run_sh(cmds)
        assert res.returncode == 0, f"POSIX sh -n failed:\n{res.stdout}\n{res.stderr}"
    print(f"  [PASS] All {len(scripts)} scripts passed POSIX `sh -n`.")


def test_mock_recovery_flow(zip_path: Path) -> None:
    print("[3/4] Running mock Android 17 recovery probe & summary simulation...")
    with tempfile.TemporaryDirectory(prefix="smali_sim_") as td:
        tmp = Path(td)
        mroot = tmp / "root"
        atmp = tmp / "aroma"
        atmp.mkdir()
        (mroot / "data/adb/magisk").mkdir(parents=True)
        (mroot / "data/adb/smalipatcher").mkdir(parents=True)
        (mroot / "data/adb/smalipatcher/patches.conf").write_text(
            "mock-hide=1\nmock-permission=1\nsecure-flag=1\nhigh-volume=0\ngnss-off=0\noverlay-any=0\n",
            encoding="utf-8",
            newline="\n",
        )
        (mroot / "system_root/system/framework").mkdir(parents=True)
        (mroot / "system_root/system/build.prop").write_text(
            "ro.product.model=Pixel 7 Pro\nro.build.version.release=17\nro.build.version.sdk=37\n"
            "ro.build.fingerprint=google/cheetah/cheetah:17/TEST:user/release-keys\n",
            encoding="utf-8",
            newline="\n",
        )
        # Create mock unstripped services.jar containing classes.dex
        with zipfile.ZipFile(mroot / "system_root/system/framework/services.jar", "w") as jf:
            jf.writestr("classes.dex", b"dex\n039\x00" + (b"\x00" * 1024))

        w_root = to_sh_path(mroot)
        w_tmp = to_sh_path(atmp)
        w_probe = to_sh_path(MODULE_DIR / "META-INF/com/google/android/smali-probe.sh")
        w_sum = to_sh_path(MODULE_DIR / "META-INF/com/google/android/smali-summary.sh")

        res = run_sh(f'SMALI_ROOT_PREFIX="{w_root}" AROMA_TMP="{w_tmp}" BOOTMODE=false sh "{w_probe}"')
        assert res.returncode == 0, f"smali-probe.sh failed:\n{res.stdout}\n{res.stderr}"
        probe = dict(l.split("=", 1) for l in (atmp / "probe.prop").read_text("utf-8").splitlines() if "=" in l)
        print("  probe.prop:", probe)
        assert probe["api"] == "37" and probe["api_ok"] == "1"
        assert probe["has_overlay_any"] == "1"
        assert probe["jar_ok"] == "1" and "Full DEX" in probe["jar_status"]
        assert probe["has_saved"] == "1" and "secure-flag" in probe["saved_list"]

        # Simulate user choosing Mode 4 (Custom) with mock_hide + secure_flag
        (atmp / "mode.prop").write_text("selected=4\n", encoding="utf-8", newline="\n")
        (atmp / "custom.prop").write_text(
            "mock_hide=1\nmock_permission=0\nsecure_flag=1\nhigh_volume=0\ngnss_off=0\noverlay_any=0\n",
            encoding="utf-8",
            newline="\n",
        )
        res = run_sh(f'AROMA_TMP="{w_tmp}" sh "{w_sum}"')
        assert res.returncode == 0, f"smali-summary.sh failed:\n{res.stdout}\n{res.stderr}"
        sprop = dict(l.split("=", 1) for l in (atmp / "summary.prop").read_text("utf-8").splitlines() if "=" in l)
        assert sprop["patch_count"] == "2" and sprop["has_warn"] == "0"
        pconf = (atmp / "patches.conf").read_text("utf-8")
        assert "mock-hide=1" in pconf and "secure-flag=1" in pconf and "mock-permission=0" in pconf
        print("  [PASS] Probe & summary generated exact patches.conf and UI metadata.")

    print("[4/4] Verifying embedded engine.jar integrity...")
    with zipfile.ZipFile(MODULE_DIR / "bin/engine.jar", "r") as ef:
        assert "classes.dex" in ef.namelist() or any(n.endswith(".class") for n in ef.namelist()), "engine.jar invalid!"
    print("  [PASS] Embedded engine.jar verified.")


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--skip-build", action="store_true")
    ap.add_argument("--zip", type=Path, default=default_zip_path())
    args = ap.parse_args()
    test_zip(args.zip, args.skip_build)
    test_sh_syntax(args.zip)
    test_mock_recovery_flow(args.zip)
    print("\nALL TESTS PASSED SUCCESSFULLY!")
