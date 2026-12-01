#!/system/bin/sh
# Action button (Magisk 28+ / KernelSU / APatch): show status or trigger pending patch.
MODDIR=${0%/*}
CFG=/data/adb/smalipatcher
echo "ANI-SmaliPatcher (Engine: SmaliPatcherReborn v0.5.1-dev)"
if [ -f "$MODDIR/pending_patch" ] || [ -f "$CFG/pending_patch" ]; then
  echo "Status          : PENDING FIRST-BOOT PATCH — running now..."
  sh "$MODDIR/repatch.sh" && rm -f "$MODDIR/pending_patch" "$CFG/pending_patch"
  exit $?
fi
echo "Patches applied : $(cat "$MODDIR/patches.applied" 2>/dev/null)"
echo "Patches wanted  : $(sed -n 's/=1$//p' "$CFG/patches.conf" 2>/dev/null | tr '\n' ' ')"
echo "Build           : $(cat "$MODDIR/fingerprint" 2>/dev/null)"
echo "Current build   : $(getprop ro.build.fingerprint)"
echo "Boot counter    : $(cat "$CFG/boot_count" 2>/dev/null)"
[ -f "$CFG/guard.log" ] && { echo "Guard log:"; tail -n 5 "$CFG/guard.log"; }
echo ""
echo "Reflash via ANI (Recovery/App) or open WebUI to change patches."
