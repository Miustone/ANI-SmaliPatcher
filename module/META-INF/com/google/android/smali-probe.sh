#!/sbin/sh
# ANI-SmaliPatcher — Live Device, ROM, Root & services.jar Pre-Flight Probe
# Runs before Screen 1 in both Recovery (BOOTMODE=0) and Root Apps (BOOTMODE=1).
# Supports SMALI_ROOT_PREFIX for offline automated testing.

AROMA_TMP="${AROMA_TMP:-/tmp/aroma}"
ROOT_PFX="${SMALI_ROOT_PREFIX:-}"
mkdir -p "$AROMA_TMP"

# Normalize BOOTMODE
IN_ANDROID=0
case "$BOOTMODE" in
  true|1) IN_ANDROID=1 ;;
  false|0) IN_ANDROID=0 ;;
  *)
    if [ -z "$ROOT_PFX" ] && (ps -A 2>/dev/null || ps 2>/dev/null) | grep -qE "zygote|surfaceflinger"; then
      IN_ANDROID=1
    fi
    ;;
esac

# Mount /data, /system and /vendor read-only in Recovery if needed
if [ -z "$ROOT_PFX" ] && [ "$IN_ANDROID" = "0" ]; then
  for mp in /data /system_root /system /vendor; do
    if [ -d "$mp" ] && ! grep -q " $mp " /proc/mounts 2>/dev/null; then
      if [ "$mp" = "/data" ]; then
        mount "$mp" >/dev/null 2>&1 || true
      else
        mount -o ro "$mp" >/dev/null 2>&1 || mount "$mp" >/dev/null 2>&1 || true
      fi
    fi
  done
fi

# Detect Root Target
CAN_MOD=0
ROOT_NAME="No Root / Encrypted /data"
if [ -d "${ROOT_PFX}/data/adb/ksu" ] || [ -f "${ROOT_PFX}/data/adb/ksu/modules.img" ]; then
  CAN_MOD=1; ROOT_NAME="KernelSU (Systemless Overlay)"
elif [ -d "${ROOT_PFX}/data/adb/ap" ]; then
  CAN_MOD=1; ROOT_NAME="APatch (Systemless Overlay)"
elif [ -d "${ROOT_PFX}/data/adb/magisk" ] || [ -d "${ROOT_PFX}/data/adb/modules" ]; then
  CAN_MOD=1; ROOT_NAME="Magisk (Systemless Magic Mount)"
elif [ -d "${ROOT_PFX}/data/adb" ]; then
  CAN_MOD=1; ROOT_NAME="Root Manager (/data/adb)"
fi

# Read device model & build.prop (prefer real hardware model over GSI/Treble 'Generic System')
MODEL=""
REL=""
API=""
FP=""
if [ -z "$ROOT_PFX" ]; then
  MODEL="$(getprop ro.product.model 2>/dev/null)"
  [ -z "$MODEL" ] && MODEL="$(getprop ro.product.vendor.model 2>/dev/null)"
  [ -z "$MODEL" ] && MODEL="$(getprop ro.product.odm.model 2>/dev/null)"
fi
for vbp in "${ROOT_PFX}/vendor/build.prop" "${ROOT_PFX}/system_root/vendor/build.prop"; do
  if [ -z "$MODEL" ] && [ -f "$vbp" ]; then
    MODEL="$(sed -n 's/^ro\.product\.vendor\.model=//p' "$vbp" | head -n1 | tr -d '\r')"
  fi
done
for bp in "${ROOT_PFX}/system_root/system/build.prop" "${ROOT_PFX}/mnt/system/system/build.prop" "${ROOT_PFX}/system/build.prop"; do
  if [ -f "$bp" ]; then
    [ -z "$MODEL" ] && MODEL="$(sed -n 's/^ro\.product\.model=//p' "$bp" | head -n1 | tr -d '\r')"
    [ -z "$REL" ]   && REL="$(sed -n 's/^ro\.build\.version\.release=//p' "$bp" | head -n1 | tr -d '\r')"
    [ -z "$API" ]   && API="$(sed -n 's/^ro\.build\.version\.sdk=//p' "$bp" | head -n1 | tr -d '\r')"
    [ -z "$FP" ]    && FP="$(sed -n 's/^ro\.build\.fingerprint=//p' "$bp" | head -n1 | tr -d '\r')"
    [ -n "$API" ] && break
  fi
done
if [ -z "$ROOT_PFX" ]; then
  [ -z "$REL" ]   && REL="$(getprop ro.build.version.release 2>/dev/null)"
  [ -z "$API" ]   && API="$(getprop ro.build.version.sdk 2>/dev/null)"
  [ -z "$FP" ]    && FP="$(getprop ro.build.fingerprint 2>/dev/null)"
fi
[ -z "$MODEL" ] && MODEL="Android Device"
[ -z "$REL" ]   && REL="Unknown"
[ -z "$API" ]   && API="0"

API_OK=0
HAS_OVERLAY_ANY=0
if [ "$API" -ge 29 ] 2>/dev/null; then API_OK=1; fi
if [ "$API" -ge 30 ] 2>/dev/null; then HAS_OVERLAY_ANY=1; fi

# Locate & inspect services.jar (check if non-stripped / contains classes.dex)
JAR_PATH=""
JAR_STATUS="Not Found"
JAR_OK=0
JAR_SIZE_MB="0"
for cand in \
  "${ROOT_PFX}/system_root/system/framework/services.jar" \
  "${ROOT_PFX}/mnt/system/system/framework/services.jar" \
  "${ROOT_PFX}/system/framework/services.jar"; do
  if [ -f "$cand" ]; then
    JAR_PATH="$cand"
    break
  fi
done

if [ -n "$JAR_PATH" ]; then
  SZ_BYTES="$(wc -c < "$JAR_PATH" 2>/dev/null | tr -d ' \r\n')"
  [ -z "$SZ_BYTES" ] && SZ_BYTES=0
  SZ_MB_TENTHS="$(( (SZ_BYTES + 52428) / 104857 ))"
  JAR_SIZE_MB="$(( SZ_MB_TENTHS / 10 )).$(( SZ_MB_TENTHS % 10 ))"
  HAS_DEX=0
  if command -v busybox >/dev/null 2>&1 && busybox unzip -l "$JAR_PATH" 2>/dev/null | grep -q 'classes.*\.dex'; then
    HAS_DEX=1
  elif command -v unzip >/dev/null 2>&1 && unzip -l "$JAR_PATH" 2>/dev/null | grep -q 'classes.*\.dex'; then
    HAS_DEX=1
  elif [ "$SZ_BYTES" -gt 1048576 ]; then
    # Fallback heuristic if unzip -l is unavailable: real unstripped services.jar is always >1 MB
    HAS_DEX=1
  fi
  if [ "$HAS_DEX" = "1" ]; then
    JAR_OK=1
    JAR_STATUS="Ready (${JAR_SIZE_MB} MB • Full DEX)"
  else
    JAR_OK=0
    JAR_STATUS="Stripped (${JAR_SIZE_MB} MB • odex/vdex only — unsupported)"
  fi
fi

# Determine Patching Engine Mode
ENGINE_MODE="Recovery Staging + Auto First-Boot ART Patch (Option 1)"
if [ "$IN_ANDROID" = "1" ]; then
  ENGINE_MODE="Live In-App ART Patching (engine.jar)"
elif [ -f "$AROMA_TMP/has_native_patcher" ]; then
  ENGINE_MODE="Instant Native Recovery DEX Patcher (Option 2)"
fi

# Read existing saved /data/adb/smalipatcher/patches.conf if present
CFG_FILE="${ROOT_PFX}/data/adb/smalipatcher/patches.conf"
HAS_SAVED=0
SAVED_LIST=""
M_HIDE=1; M_PERM=1; M_SEC=0; M_VOL=0; M_GNSS=0; M_OVR=0
if [ -f "$CFG_FILE" ]; then
  HAS_SAVED=1
  M_HIDE=0; M_PERM=0; M_SEC=0; M_VOL=0; M_GNSS=0; M_OVR=0
  for p in mock-hide mock-permission secure-flag high-volume gnss-off overlay-any; do
    v="$(sed -n "s/^$p=//p" "$CFG_FILE" 2>/dev/null | tail -n1 | tr -d '\r')"
    if [ "$v" = "1" ]; then
      SAVED_LIST="${SAVED_LIST:+$SAVED_LIST, }$p"
      case "$p" in
        mock-hide)       M_HIDE=1 ;;
        mock-permission) M_PERM=1 ;;
        secure-flag)     M_SEC=1 ;;
        high-volume)     M_VOL=1 ;;
        gnss-off)        M_GNSS=1 ;;
        overlay-any)     M_OVR=1 ;;
      esac
    fi
  done
  [ -z "$SAVED_LIST" ] && SAVED_LIST="(none)"
fi

# Pre-seed custom.prop so form() checkboxes reflect saved profile or safe defaults
cat > "$AROMA_TMP/custom.prop" <<EOF
mock_hide=$M_HIDE
mock_permission=$M_PERM
secure_flag=$M_SEC
high_volume=$M_VOL
gnss_off=$M_GNSS
overlay_any=$M_OVR
EOF

# Write probe.prop for aroma-config
cat > "$AROMA_TMP/probe.prop" <<EOF
device_info=$MODEL (Android $REL • API $API)
api=$API
api_ok=$API_OK
has_overlay_any=$HAS_OVERLAY_ANY
can_modify=$CAN_MOD
root_name=$ROOT_NAME
jar_ok=$JAR_OK
jar_status=$JAR_STATUS
engine_mode=$ENGINE_MODE
has_saved=$HAS_SAVED
saved_list=$SAVED_LIST
in_android=$IN_ANDROID
EOF
exit 0
