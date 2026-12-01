#!/system/bin/sh
# ANI-SmaliPatcher — Dual-Mode On-Device services.jar Patcher Installer
# Drives BOTH Custom Recovery (ANI Touch GUI) and Root Apps (ANI VolKey Selector)
# from a single aroma-config.
#
# Supports:
#   - Mode 1 (BOOTMODE=1 / Android App): Immediate live patching via ART + engine.jar
#   - Mode 2 (BOOTMODE=0 / Custom Recovery):
#       * If native arm64/arm32 patcher binary (bin/smalipatcher-native-<arch>) is present:
#         Instant native in-recovery DEX patching (Option 2 — zero second reboot!)
#       * Otherwise (Option 1 — 100% upstream engine.jar):
#         Stages module + patches.conf + pending_patch so service.sh auto-patches on first boot!

SKIPUNZIP=1

# 1. Load AROMA-Next Module Helper Library
unzip -qjo "$ZIPFILE" 'META-INF/com/google/android/aroma-mod-lib.sh' -d "$TMPDIR" >/dev/null 2>&1
[ -f "$TMPDIR/aroma-mod-lib.sh" ] && . "$TMPDIR/aroma-mod-lib.sh"

# Normalize BOOTMODE
case "$BOOTMODE" in
  true|1)  BOOTMODE=true ;;
  false|0) BOOTMODE=false ;;
  *)
    if (ps -A 2>/dev/null || ps 2>/dev/null) | grep -qE "zygote|surfaceflinger"; then
      BOOTMODE=true
    else
      BOOTMODE=false
    fi
    ;;
esac

# 2. In BOOTMODE=1 (Magisk / KernelSU / APatch App), automatically launch
#    AROMA-Next's built-in Volume Key Selector from the exact same aroma-config!
if command -v aroma_run_config_if_needed >/dev/null 2>&1; then
  aroma_run_config_if_needed
fi

ui_print "********************************************"
ui_print "             ANI-SmaliPatcher                "
ui_print "   On-Device services.jar Patcher (A10-17)  "
ui_print "********************************************"
ui_print "  UI: AROMA-Next-Installer (Miustone)"
ui_print "  Engine: SmaliPatcherReborn (saadnahid7)"
ui_print ""

command -v aroma_progress >/dev/null 2>&1 && aroma_progress 0.12 "Extracting module payload..."
unzip -o "$ZIPFILE" -x 'META-INF/*' -d "$MODPATH" >/dev/null 2>&1 || abort "! Failed to extract module files"
. "$MODPATH/lib.sh"

AROMA_PROP_DIR="${AROMA_TMP:-/tmp/aroma}"
mkdir -p "$CFG"

# 3. Apply user patch selection from ANI (or keep existing / defaults)
if [ -f "$AROMA_PROP_DIR/patches.conf" ]; then
  cp -f "$AROMA_PROP_DIR/patches.conf" "$CFG/patches.conf"
  ui_print "- Saved ANI patch selection to $CFG/patches.conf"
else
  ensure_conf
  ui_print "- Using existing/default $CFG/patches.conf"
fi

# Read target ROM API & fingerprint (works in both Recovery and Booted Android)
detect_rom_info() {
  ROM_API=""
  ROM_FP=""
  ROM_JAR=""
  if [ "$BOOTMODE" = "true" ]; then
    ROM_API="$(getprop ro.build.version.sdk 2>/dev/null)"
    ROM_FP="$(getprop ro.build.fingerprint 2>/dev/null)"
  else
    for mp in /system_root /system; do
      if [ -d "$mp" ] && ! grep -q " $mp " /proc/mounts 2>/dev/null; then
        mount -o ro "$mp" >/dev/null 2>&1 || mount "$mp" >/dev/null 2>&1 || true
      fi
    done
    for bp in /system_root/system/build.prop /mnt/system/system/build.prop /system/build.prop; do
      if [ -f "$bp" ]; then
        ROM_API="$(sed -n 's/^ro\.build\.version\.sdk=//p' "$bp" | head -n1 | tr -d '\r')"
        ROM_FP="$(sed -n 's/^ro\.build\.fingerprint=//p' "$bp" | head -n1 | tr -d '\r')"
        [ -n "$ROM_API" ] && break
      fi
    done
    for j in /system_root/system/framework/services.jar /mnt/system/system/framework/services.jar /system/framework/services.jar; do
      if [ -f "$j" ]; then
        ROM_JAR="$j"
        break
      fi
    done
  fi
  [ -z "$ROM_API" ] && ROM_API="$(getprop ro.build.version.sdk 2>/dev/null)"
  [ -z "$ROM_FP" ] && ROM_FP="$(getprop ro.build.fingerprint 2>/dev/null)"
}

detect_rom_info
[ "$ROM_API" -ge 29 ] 2>/dev/null || abort "! Android 10+ (API 29+) required, detected API '${ROM_API:-unknown}'"
ui_print "- Detected Android API $ROM_API"
[ -n "$ROM_FP" ] && ui_print "- Build: $ROM_FP"

# Build CSV patch list respecting API level (overlay-any requires API 30+)
collect_patches_csv() {
  local out="" p v
  for p in $ALL_PATCHES; do
    v="$(sed -n "s/^$p=//p" "$CFG/patches.conf" 2>/dev/null | tail -n1 | tr -d '\r')"
    [ "$v" = "1" ] || continue
    if [ "$p" = "overlay-any" ] && [ "$ROM_API" -lt 30 ] 2>/dev/null; then
      ui_print "- Skipping overlay-any (requires Android 11+ / API 30+)"
      continue
    fi
    out="${out:+$out,}$p"
  done
  echo "$out"
}

PATCHES="$(collect_patches_csv)"
[ -n "$PATCHES" ] || abort "! No patch selected. Enable at least one patch and retry."
ui_print "- Selected patches: $PATCHES"

# Detect native in-recovery DEX patcher binary (Option 2) if bundled
NATIVE_BIN=""
case "$(uname -m)" in
  aarch64|arm64*) [ -f "$MODPATH/bin/smalipatcher-native-arm64" ] && NATIVE_BIN="$MODPATH/bin/smalipatcher-native-arm64" ;;
  armv7*|armv8*|arm*) [ -f "$MODPATH/bin/smalipatcher-native-arm32" ] && NATIVE_BIN="$MODPATH/bin/smalipatcher-native-arm32" ;;
esac
[ -n "$NATIVE_BIN" ] && chmod 0755 "$NATIVE_BIN" 2>/dev/null || true

# 4. Execute Patching Engine
if [ "$BOOTMODE" = "true" ] && command -v app_process >/dev/null 2>&1; then
  # Booted Android (Magisk / KSU / APatch App): Immediate live patching via ART + engine.jar
  command -v aroma_progress >/dev/null 2>&1 && aroma_progress 0.30 "Locating original services.jar..."
  find_source || abort "! services.jar not found or hidden by an active module"
  command -v aroma_progress >/dev/null 2>&1 && aroma_progress 0.45 "Patching services.jar via engine.jar..."
  run_patch "$PATCHES" || abort "! Patching failed. Check $CFG/last-patch.log"
  rm -f "$MODPATH/pending_patch" "$CFG/pending_patch"
  command -v aroma_progress >/dev/null 2>&1 && aroma_progress 0.92 "Finalizing permissions & guards..."
  ui_print ""
  ui_print "- Patched live via ART engine.jar! Reboot to activate."
elif [ -n "$NATIVE_BIN" ] && [ -f "$ROM_JAR" ]; then
  # Custom Recovery Option 2: Instant Native DEX Patching directly in Recovery!
  command -v aroma_progress >/dev/null 2>&1 && aroma_progress 0.35 "Patching services.jar natively in Recovery..."
  mkdir -p "$MODPATH/system/framework"
  OUT_JAR="$MODPATH/system/framework/services.jar"
  LOG="$CFG/last-patch.log"
  ui_print "- Engine: Native Recovery DEX Patcher (Instant Mode)"
  ui_print "- Source: $ROM_JAR"
  "$NATIVE_BIN" --in "$ROM_JAR" --out "$OUT_JAR.new" --api "$ROM_API" --patches "$PATCHES" > "$LOG" 2>&1
  RC=$?
  tail -n 6 "$LOG" | while IFS= read -r l; do ui_print "  $l"; done
  if [ "$RC" -ne 0 ] || [ ! -s "$OUT_JAR.new" ]; then
    rm -f "$OUT_JAR.new"
    abort "! Native recovery patching failed! See $LOG"
  fi
  mv -f "$OUT_JAR.new" "$OUT_JAR"
  # Create stale AOT placeholders from mounted /system_root or /system
  SYS_PREFIX=""
  case "$ROM_JAR" in
    /system_root/system/*) SYS_PREFIX="/system_root" ;;
    /mnt/system/system/*)  SYS_PREFIX="/mnt/system" ;;
  esac
  for f in /system/framework/services.jar.prof /system/framework/services.jar.bprof \
           /system/framework/services.jar.fsv_meta \
           /system/framework/oat/*/services.odex /system/framework/oat/*/services.vdex /system/framework/oat/*/services.art \
           /system/framework/oat/*/services.odex.fsv_meta /system/framework/oat/*/services.vdex.fsv_meta; do
    if [ -f "${SYS_PREFIX}${f}" ]; then
      mkdir -p "$MODPATH$(dirname "$f")"
      : > "$MODPATH$f"
    fi
  done
  # Capture real booted Android fingerprint on first boot via post-fs-data.sh
  # (Recovery's ro.build.fingerprint can differ from booted Android on Treble/A15+ devices)
  rm -f "$MODPATH/fingerprint"
  : > "$MODPATH/fingerprint.pending"
  echo "$PATCHES" > "$MODPATH/patches.applied"
  sha256sum "$ROM_JAR" | cut -d' ' -f1 > "$MODPATH/orig.sha256"
  sha256sum "$OUT_JAR" | cut -d' ' -f1 > "$MODPATH/patched.sha256"
  echo 0 > "$CFG/boot_count"
  rm -f "$MODPATH/pending_patch" "$CFG/pending_patch"
  command -v aroma_progress >/dev/null 2>&1 && aroma_progress 0.92 "Finalizing permissions & guards..."
  ui_print ""
  ui_print "- Patched INSTANTLY in Recovery! Just reboot once!"
else
  # Custom Recovery Option 1: Stage module + pending_patch for automatic First-Boot ART patching
  command -v aroma_progress >/dev/null 2>&1 && aroma_progress 0.50 "Staging module for first-boot ART patching..."
  [ -f "$ROM_JAR" ] && ui_print "- Verified source JAR: $ROM_JAR"
  echo "$PATCHES" > "$MODPATH/pending_patch"
  echo "$PATCHES" > "$CFG/pending_patch"
  echo 0 > "$CFG/boot_count"
  # Keep $MODPATH/system absent until service.sh creates & hashes the patched services.jar
  rm -rf "$MODPATH/system"
  command -v aroma_progress >/dev/null 2>&1 && aroma_progress 0.92 "Finalizing staged module..."
  ui_print ""
  ui_print "- [Recovery Mode - Option 1] Module & config installed!"
  ui_print "- ART (app_process) is not running in Recovery, so"
  ui_print "  service.sh will automatically patch services.jar via"
  ui_print "  engine.jar right after Android boots (zero PC needed!)."
  ui_print "- Wait for the 'ANI-SmaliPatcher' notification after boot,"
  ui_print "  then reboot once more to activate your patches."
fi

rm -f "$CFG/orig-services.jar"
set_perm_recursive "$MODPATH" 0 0 0755 0644
for s in action.sh applicable.sh post-fs-data.sh repatch.sh service.sh uninstall.sh; do
  [ -f "$MODPATH/$s" ] && chmod 0755 "$MODPATH/$s" 2>/dev/null || true
done
[ -n "$NATIVE_BIN" ] && chmod 0755 "$NATIVE_BIN" 2>/dev/null || true

command -v aroma_progress >/dev/null 2>&1 && aroma_progress 1.00 "ANI-SmaliPatcher installation complete!"
