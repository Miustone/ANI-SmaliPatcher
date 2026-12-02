<div align="center">

# ANI-SmaliPatcher

**Instant On-Device Android 10–17 `services.jar` Patcher (`0.21s` Native In-Recovery!) — Powered by [AROMA-Next-Installer (`ANI`)](https://github.com/Miustone/AROMA-Next-Installer) & [SmaliPatcherReborn](https://github.com/saadnahid7/SmaliPatcherReborn) — Zero PC Required!**

[![Build & Release](https://github.com/Miustone/ANI-SmaliPatcher/actions/workflows/release.yml/badge.svg)](https://github.com/Miustone/ANI-SmaliPatcher/actions/workflows/release.yml)
[![GitHub Release](https://img.shields.io/github/v/release/Miustone/ANI-SmaliPatcher?include_prereleases&label=Release&color=0099CC)](https://github.com/Miustone/ANI-SmaliPatcher/releases)
[![Engine](https://img.shields.io/badge/Engine-Native%20C11%20(0.21s)%20%2B%20Reborn%20v0.5.1--dev-00AA55)](native/smalipatcher_native.c)
[![UI](https://img.shields.io/badge/UI-ANI%20V26.12--RC4%20%2B%20ANF-0099CC)](https://github.com/Miustone/AROMA-Next-Installer)
[![CI Action](https://img.shields.io/badge/CI-aroma--next--action%40v1-6f42c1)](https://github.com/Miustone/aroma-next-action)
[![License](https://img.shields.io/badge/License-MIT-blue)](LICENSE)

[Screenshots](#screenshots) • [Supported Patches](#supported-patches-android-1017--api-2937) • [Dual-Engine Architecture](#dual-engine-architecture-option-2-native-recovery--option-1-art) • [Zero-Bloat CI Magic](#zero-bloat-ci-magic-miustonearoma-next-actionv1) • [Building & Testing](#building--testing-locally) • [Changelog](CHANGELOG.md)

</div>

---

> [!IMPORTANT]
> **🚀 FULL TOUCH GUI EVERYWHERE — Bye-bye Volume-Key menus! (`ANI V26.12-RC4`)**
> Flash **ANY** ANI ZIP (Modules, AnyKernel3 Kernels, `ANI-SmaliPatcher.zip`, Demo, ANF Filemanager, DFE+RO2RW) directly inside **Magisk, KernelSU & APatch Manager** or **Custom Recovery** — opens the **exact same 60–120Hz Material 3 Touch GUI + Stereo Speaker Audio**, with **1-Tap Recovery Handover** (`openrecoveryscript` + preset replay) for live partition writes! *(Automatic Volume-Key fallback on Android <10 / headless)*

**ANI-SmaliPatcher** brings full **Smali Patcher** (`services.jar`) patching directly onto your Android phone — **no PC, no ADB, no Java required in Recovery!**

Flashing a single ZIP gives you:
- **Custom Recovery (`BOOTMODE=0` — TWRP / OrangeFox / AERA / PitchBlack):** Full **60–120Hz AMOLED Modern Material 3 Touch GUI** (`ANI`) + our **108 KB static C11 native DEX patcher** (`smalipatcher-native-arm64/arm32`) that patches a full 25 MB multi-DEX Android 17 `services.jar` **instantly in `0.21 seconds`** right inside Recovery — just **one reboot** and you're live!
- **Magisk / KernelSU / APatch App (`BOOTMODE=1` — Android 10–17+):** The **exact same `aroma-config`** now launches the **full 60–120Hz Material 3 Touch GUI + Stereo Speaker Audio** directly inside Android via **`ANI V26.12-RC4`** (automatic Volume-Key fallback on Android <10 / headless) and patches live via `SmaliPatcherReborn`'s upstream `engine.jar` (plus WebUI support)!
- **Built-in `ANF` Bootloop-Saver:** Launch **AROMA-Next-Filemanager** directly from the wizard to manage modules, inspect `/data/adb/smalipatcher/last-patch.log`, or disable all modules in 1 tap.

---

## Screenshots

<p align="center">
  <em>Captured live on Google Pixel 7 Pro (<code>cheetah</code>, Android 17 • API 37) • OrangeFox R12.0 • AMOLED Modern (Monochrome White Default) + Google Sans — Click any thumbnail for full QHD+ resolution</em>
</p>

<div align="center">
  <table>
    <tr>
      <td align="center">
        <a href="screenshots/01-welcome-dashboard.png">
          <img src="screenshots/thumbs/01-welcome-dashboard.png" width="185" alt="Welcome & Live Device Dashboard">
        </a><br>
        <sub><b>1. Welcome &amp; Live Probe</b></sub>
      </td>
      <td align="center">
        <a href="screenshots/02-preset-hub.png">
          <img src="screenshots/thumbs/02-preset-hub.png" width="185" alt="Preset Hub & Restore Profile">
        </a><br>
        <sub><b>2. Presets, Restore &amp; ANF</b></sub>
      </td>
      <td align="center">
        <a href="screenshots/03-custom-patches.png">
          <img src="screenshots/thumbs/03-custom-patches.png" width="185" alt="Custom Patch Selection">
        </a><br>
        <sub><b>3. Custom Patch Selection</b></sub>
      </td>
    </tr>
    <tr>
      <td align="center">
        <a href="screenshots/04-review-ready.png">
          <img src="screenshots/thumbs/04-review-ready.png" width="185" alt="Review & Safety Guards">
        </a><br>
        <sub><b>4. Review &amp; Safety Guards</b></sub>
      </td>
      <td align="center">
        <a href="screenshots/05-live-native-patch.png">
          <img src="screenshots/thumbs/05-live-native-patch.png" width="185" alt="Instant Native Recovery Patch Log">
        </a><br>
        <sub><b>5. Live Native Patch (0.21s!)</b></sub>
      </td>
      <td align="center">
        <a href="screenshots/06-install-complete.png">
          <img src="screenshots/thumbs/06-install-complete.png" width="185" alt="Installation Complete & Reboot">
        </a><br>
        <sub><b>6. Complete &amp; 1-Tap Reboot</b></sub>
      </td>
    </tr>
  </table>
</div>

---

## Supported Patches (Android 10–17 / API 29–37)

| Patch ID | Effect | Notes |
| :--- | :--- | :--- |
| **`mock-hide`** | Hides mock-location flag (`Location.isMock()` stays `false`). | Included in *Mock Location Bundle* |
| **`mock-permission`** | Test providers work without selecting a mock location app in Developer Options. | Included in *Mock Location Bundle* |
| **`secure-flag`** | Disables `FLAG_SECURE` so screenshots & screen recording work everywhere. | Included in *Privacy & Media* |
| **`high-volume`** | Disables the safe-volume headphone warning popup. | Android 10–17 (`AudioService` & `SoundDoseHelper`) |
| **`gnss-off`** | Ignores real GPS/GNSS hardware fixes (`[!]`). | Pair with a mock location app |
| **`overlay-any`** | Allows overlays to override any target resource (A11+) & install differently signed overlays (A13+) (`[!!]`). | Automatically hidden on Android 10 (API 29) |

### Verified Live on Real Hardware
| Device | Android | Recovery / Root | Native Recovery Patch Time | Verified Live in Booted Android |
| :--- | :--- | :--- | :--- | :--- |
| **Google Pixel 7 Pro** (`cheetah`) | **Android 17 (API 37)** | OrangeFox R12.0 + Magisk | **`0.21s`** (25.5 MB `services.jar`, 3/3 DEX modified) | First-try clean boot, exact SHA-256 mounted, `cmd location` test provider added & `Location[...]` verified with **no `mock` flag**! |

> **100% Systemless & Protected by 4 Built-In Safety Guards:**
> - Original `/system/framework/services.jar` is **never modified** — the patched copy is overlaid systemlessly with zero-byte AOT cache placeholders (`services.odex`, `services.vdex`, `services.art`, `services.jar.prof`).
> - **SHA-256 Integrity Guard** prevents mounting an incomplete or corrupt JAR.
> - **3-Boot Automatic Bootloop Guard** disables the module automatically if Android fails to complete boot twice.
> - **ROM Update Fingerprint Guard** captures your booted Android fingerprint (`fingerprint.pending` → `fingerprint`) on first boot and safely disables the module after any future OTA/ROM update.

---

## Dual-Engine Architecture (Option 2 Native Recovery + Option 1 ART)

| Environment | UI | Patching Engine | Speed & Reboots |
| :--- | :--- | :--- | :--- |
| **Custom Recovery (`BOOTMODE=0`)** | 60–120Hz **ANI** Touch GUI | **Native C11 Static DEX Patcher** (`native/smalipatcher_native.c`, `108 KB` `arm64` / `100 KB` `arm32`, DEX `035–041` + 4-byte zipalign + SHA-1/Adler-32) | **`~0.2s` live in Recovery → 1 Reboot!** |
| **Root Manager App (`BOOTMODE=1`)** | **Full 60–120Hz ANI Touch GUI + Stereo Audio** *(VolKey fallback on Android <10)* | Upstream **`SmaliPatcherReborn`** `engine.jar` (`dexlib2` via Android ART `app_process`) | Live in-app → 1 Reboot! |
| **Post-Install Re-Patching** | KernelSU / Magisk **WebUI** & Action Button | `repatch.sh` + `engine.jar` (shares `/data/adb/smalipatcher/patches.conf` with ANI!) | Toggle patches anytime! |

*(If native binaries are ever omitted on an exotic architecture, `customize.sh` automatically falls back to **Option 1**: staging `pending_patch` so `service.sh` auto-patches via ART `engine.jar` on first boot with zero PC needed!)*

---

## Zero-Bloat CI Magic (`Miustone/aroma-next-action@v1`)

Just like **[`ADSD`](https://github.com/Miustone/ADSD)**, **[`NLSound`](https://github.com/Miustone/NLSound)**, and **[`AROMA-Next-AnyKernel3`](https://github.com/Miustone/AROMA-Next-AnyKernel3)**, this repository commits **zero ~6 MB `ANI` binaries, zero fonts, and zero theme PNGs** into Git!

```text
  ANI-SmaliPatcher/module/ (Pure Source + Patchers)    Miustone/AROMA-Next-Installer (Release)
  ├─ module.prop, customize.sh, lib.sh, guards        ├─ arm64-v8a & armeabi-v7a ANI+ANF binaries
  ├─ bin/smalipatcher-native-{arm64,arm32} (108 KB)   ├─ AMOLED Modern + 7 Classic Themes
  ├─ bin/engine.jar + webroot/index.html              ├─ 17 Material 3 Icons + 7 SIL OFL Fonts
  └─ META-INF/.../aroma-config + smali-{probe,sum}.sh └─ update-binary & aroma-mod-lib.sh
                         │                                           │
                         └─────────────────────┬─────────────────────┘
                                               ▼
                        [ Miustone/aroma-next-action@v1 (template: magisk) ]
                         + 4-Stage Verification Suite (tests/test_smalipatcher.py)
                                               │
                                               ▼
                       dist/ANI-SmaliPatcher-v1.0-RC1.zip  (Ready to flash!)
```

- **Zero Binary Bloat in Git:** 277 upstream `ANI` binaries & UI assets are merged dynamically in [`.github/workflows/release.yml`](.github/workflows/release.yml) via **[`Miustone/aroma-next-action@v1`](https://github.com/Miustone/aroma-next-action)**.
- **Automatic `ANI` + `ANF` Upgrades:** Every future release of `AROMA-Next-Installer` flows automatically into `ANI-SmaliPatcher` without touching a single vendored file.

---

## Building & Testing Locally

```bash
# Build dist/ANI-SmaliPatcher-v1.0-RC1.zip locally
# (auto-fetches & caches ANI Magisk Template into .aroma-cache/, or pass --aroma-zip <path> offline)
python build.py

# Run 4-stage automated verification suite (ZIP audit, Edify parser, POSIX sh -n, Android 17 mock probe)
python tests/test_smalipatcher.py
```

Rebuilding the optional native C11 in-recovery DEX patcher (`native/smalipatcher_native.c`) with Zig (`zig cc`):
```bash
zig cc -target aarch64-linux-musl -static -O2 -s -std=c11 -D_POSIX_C_SOURCE=200809L -I<zlib-inc> native/smalipatcher_native.c <zlib-srcs> -o module/bin/smalipatcher-native-arm64
zig cc -target arm-linux-musleabihf -mcpu=cortex_a7 -static -O2 -s -std=c11 -D_POSIX_C_SOURCE=200809L -I<zlib-inc> native/smalipatcher_native.c <zlib-srcs> -o module/bin/smalipatcher-native-arm32
```

---

## Credits & Licenses

- **SmaliPatcherReborn Engine, Patch Catalog & Safety Guards:** **[saadnahid7](https://github.com/saadnahid7/SmaliPatcherReborn)** (MIT License) — thanks to **fOmey** (original Smali Patcher) and **sabpprook** (SmaliPatcherEx).
- **ANI-SmaliPatcher Native C11 In-Recovery DEX Patcher, `ANI`, `ANF` & `aroma-next-action`:** **[Miustone](https://github.com/Miustone/AROMA-Next-Installer)** (MIT / Apache License 2.0, based on 2013 Ahmad Amarullah `amarullz`).
