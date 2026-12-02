# Changelog — ANI-SmaliPatcher

## v1.1 — 2026-12-02
- **Upgraded to AROMA-Next-Installer (`ANI`) `V26.12-RC4` — Native Android Touch GUI & Stereo Speaker Audio in `BOOTMODE=1`:**
  - Flashing `ANI-SmaliPatcher.zip` directly inside **Magisk, KernelSU, or APatch Manager** on Android 10–17+ now launches the **full 60–120Hz AMOLED Modern Material 3 Touch GUI + Stereo Speaker UI sounds** right over Android (automatic Volume-Key fallback on Android <10 / headless).
  - Adds Full-Screen Landscape Rotation (`0°/90°/180°/270°` keeping Appearance menu open), accurate local status-bar clock, 5 Live Sound Packs, and refined haptics.

## v1.0-RC1 — 2026-11-27
- **Native In-Recovery DEX Patcher (`native/smalipatcher_native.c` — Option 2):**
  - Pure C11 static `arm64-v8a` (`108 KB`) & `armeabi-v7a` (`100 KB`) binary implementing all 6 `SmaliPatcherReborn` patches (`mock-hide`, `mock-permission`, `secure-flag`, `high-volume`, `gnss-off`, `overlay-any`) directly in Custom Recovery — **0 Java, 0 ART, 0 second reboot!**
  - Supports DEX `035–041` (including Android 15+ multi-DEX containers), full 256-entry Dalvik opcode width & switch/array payload decoding, exact in-place patching preserving instruction boundaries & `try_item` tables, DEX SHA-1 + Adler-32 recomputation, and 4-byte zipaligned (`0xd935`) `STORED` JAR output.
  - Live-verified on **Google Pixel 7 Pro (`cheetah`, Android 17 / API 37, OrangeFox R12.0 + Magisk)**: patched all 3 DEX files (`25.5 MB` `services.jar`) in **`0.21 seconds`**, booted cleanly on first try, and verified `mock-permission` + `mock-hide` (`Location[...]` with no `mock` flag) live via `cmd location` & `dumpsys location`.
- **AROMA-Next-Installer (`ANI`) V26.11-RC5 Touch GUI + Dual-Mode Engine:**
  - Single `aroma-config` drives **AMOLED Modern Material 3 Touch GUI** in Custom Recovery (`BOOTMODE=0`) and native C **Volume Key Selector** in Magisk / KernelSU / APatch (`BOOTMODE=1`), plus built-in **AROMA-Next-Filemanager (`ANF`) Bootloop-Saver**.
  - Live pre-flight probe (`smali-probe.sh`) detects hardware model, Android API (`29–37+`), Root Manager, unstripped `services.jar` (`classes*.dex`), and saved `/data/adb/smalipatcher/patches.conf`.
  - Automatic Option 1 fallback (`service.sh` first-boot ART auto-patching via upstream `engine.jar`) and WebUI (`webroot/index.html`) support.
  - First-boot Android fingerprint capture (`fingerprint.pending` → `fingerprint`) in `post-fs-data.sh` so ROM-Update Guard works cleanly across Recovery & booted Android on Treble/Android 15–17+ devices.
- **Zero-Bloat CI Packaging:**
  - Packaged via `Miustone/aroma-next-action@v1` (`template: magisk`, zero ~6 MB `ANI` binaries committed to Git) with 4-stage automated verification (`tests/test_smalipatcher.py`).
