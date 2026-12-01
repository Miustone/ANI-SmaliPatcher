#!/sbin/sh
# ANI-SmaliPatcher — Resolve chosen preset/custom flags into patches.conf & summary.txt
AROMA_TMP="${AROMA_TMP:-/tmp/aroma}"
mkdir -p "$AROMA_TMP"

read_prop() {
  local f="$AROMA_TMP/$1" k="$2" d="$3" v=""
  if [ -f "$f" ]; then
    v="$(sed -n "s/^${k}=//p" "$f" 2>/dev/null | head -n1 | tr -d '\r')"
  fi
  [ -n "$v" ] && echo "$v" || echo "$d"
}

MODE="$(read_prop "mode.prop" "selected" "1")"
API="$(read_prop "probe.prop" "api" "34")"
HAS_OVR="$(read_prop "probe.prop" "has_overlay_any" "1")"

M_HIDE=0; M_PERM=0; M_SEC=0; M_VOL=0; M_GNSS=0; M_OVR=0
PRESET_NAME="Custom Selection"

case "$MODE" in
  1)
    PRESET_NAME="Mock Location Bundle (Recommended)"
    M_HIDE=1; M_PERM=1
    ;;
  2)
    PRESET_NAME="Privacy & Media Bundle"
    M_SEC=1; M_VOL=1
    ;;
  3)
    PRESET_NAME="Mock + Secure Screenshots"
    M_HIDE=1; M_PERM=1; M_SEC=1
    ;;
  4)
    PRESET_NAME="Custom Patch Selection"
    M_HIDE="$(read_prop "custom.prop" "mock_hide" "0")"
    M_PERM="$(read_prop "custom.prop" "mock_permission" "0")"
    M_SEC="$(read_prop "custom.prop" "secure_flag" "0")"
    M_VOL="$(read_prop "custom.prop" "high_volume" "0")"
    M_GNSS="$(read_prop "custom.prop" "gnss_off" "0")"
    M_OVR="$(read_prop "custom.prop" "overlay_any" "0")"
    ;;
  5)
    PRESET_NAME="Saved Profile Restore"
    M_HIDE="$(read_prop "custom.prop" "mock_hide" "1")"
    M_PERM="$(read_prop "custom.prop" "mock_permission" "1")"
    M_SEC="$(read_prop "custom.prop" "secure_flag" "0")"
    M_VOL="$(read_prop "custom.prop" "high_volume" "0")"
    M_GNSS="$(read_prop "custom.prop" "gnss_off" "0")"
    M_OVR="$(read_prop "custom.prop" "overlay_any" "0")"
    ;;
esac

[ "$HAS_OVR" != "1" ] && M_OVR=0

cat > "$AROMA_TMP/patches.conf" <<EOF
mock-hide=$M_HIDE
mock-permission=$M_PERM
secure-flag=$M_SEC
high-volume=$M_VOL
gnss-off=$M_GNSS
overlay-any=$M_OVR
EOF

COUNT=0
LIST_TEXT=""
HAS_WARN=0
if [ "$M_HIDE" = "1" ]; then COUNT=$((COUNT+1)); LIST_TEXT="${LIST_TEXT}  • Hide Mock Location Flag (mock-hide)\n"; fi
if [ "$M_PERM" = "1" ]; then COUNT=$((COUNT+1)); LIST_TEXT="${LIST_TEXT}  • Mock Apps Without Dev Setting (mock-permission)\n"; fi
if [ "$M_SEC"  = "1" ]; then COUNT=$((COUNT+1)); LIST_TEXT="${LIST_TEXT}  • Allow Secure Screenshots (secure-flag)\n"; fi
if [ "$M_VOL"  = "1" ]; then COUNT=$((COUNT+1)); LIST_TEXT="${LIST_TEXT}  • Disable High Volume Warning (high-volume)\n"; fi
if [ "$M_GNSS" = "1" ]; then COUNT=$((COUNT+1)); HAS_WARN=1; LIST_TEXT="${LIST_TEXT}  • [!] Disable Real GPS/GNSS Updates (gnss-off)\n"; fi
if [ "$M_OVR"  = "1" ]; then COUNT=$((COUNT+1)); HAS_WARN=1; LIST_TEXT="${LIST_TEXT}  • [!!] Overlay Any / Unsigned Overlays (overlay-any)\n"; fi
[ "$COUNT" = "0" ] && LIST_TEXT="  (None selected — go Back and enable at least 1 patch!)\n"

DEV="$(read_prop "probe.prop" "device_info" "Android Device")"
ROOT="$(read_prop "probe.prop" "root_name" "Root Manager")"
JAR="$(read_prop "probe.prop" "jar_status" "Unknown")"
ENG="$(read_prop "probe.prop" "engine_mode" "On-Device")"

printf '%b' "Preset: ${PRESET_NAME}\nDevice: ${DEV}\nTarget: ${ROOT}\nservices.jar: ${JAR}\nEngine: ${ENG}\n\nSelected Patches (${COUNT}):\n${LIST_TEXT}\nBuilt-In Safety Guards:\n  • SHA-256 integrity check before mount\n  • 3-boot automatic Bootloop Guard\n  • ROM Update fingerprint mismatch guard\n  • 100% Systemless (original services.jar untouched)\n" > "$AROMA_TMP/summary.txt"

cat > "$AROMA_TMP/summary.prop" <<EOF
preset_name=$PRESET_NAME
patch_count=$COUNT
has_warn=$HAS_WARN
EOF
exit 0
