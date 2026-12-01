#!/system/bin/sh
# Late boot:
# 1) Reset boot-loop guard counter once Android has fully booted.
# 2) If installed in Custom Recovery (Option 1 without ART), automatically run
#    engine.jar on first boot to patch services.jar with zero PC required!
MODDIR=${0%/*}
CFG=/data/adb/smalipatcher
mkdir -p "$CFG"

until [ "$(getprop sys.boot_completed)" = "1" ]; do sleep 3; done
sleep 15
echo 0 > "$CFG/boot_count"

if [ -f "$MODDIR/pending_patch" ] || [ -f "$CFG/pending_patch" ]; then
  echo "$(date) [service.sh] First-boot auto-patch triggered (installed from Recovery)" >> "$CFG/auto-patch.log"
  if sh "$MODDIR/repatch.sh" >> "$CFG/auto-patch.log" 2>&1; then
    rm -f "$MODDIR/pending_patch" "$CFG/pending_patch"
    echo "$(date) [service.sh] Auto-patch succeeded! Reboot once to activate." >> "$CFG/auto-patch.log"
    if command -v cmd >/dev/null 2>&1; then
      cmd notification post -S bigtext -t "ANI-SmaliPatcher" "ani_smalipatcher_done" \
        "services.jar patched successfully! Reboot once to activate your selected patches." >/dev/null 2>&1 || true
    fi
  else
    echo "$(date) [service.sh] Auto-patch failed — see $CFG/last-patch.log" >> "$CFG/auto-patch.log"
    if command -v cmd >/dev/null 2>&1; then
      cmd notification post -S bigtext -t "ANI-SmaliPatcher" "ani_smalipatcher_fail" \
        "On-device patching failed. Check /data/adb/smalipatcher/last-patch.log or open WebUI." >/dev/null 2>&1 || true
    fi
  fi
fi
