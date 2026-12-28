#!/bin/bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
BACKUP_DIR="$REPO_DIR/backup"

if [ "$(id -u)" -ne 0 ]; then
    echo "Re-running with sudo..."
    exec sudo "$0" "$@"
fi

echo "Removing /Library/Extensions/AMDAudioES8336.kext..."
rm -rf "/Library/Extensions/AMDAudioES8336.kext"

if [ -d "$BACKUP_DIR/AMDMicrophoneContinuity.kext" ]; then
    echo "Restoring AMDMicrophoneContinuity.kext from backup..."
    cp -R "$BACKUP_DIR/AMDMicrophoneContinuity.kext" "/Library/Extensions/AMDMicrophoneContinuity.kext"
    chown -R root:wheel "/Library/Extensions/AMDMicrophoneContinuity.kext"
    chmod -R 755 "/Library/Extensions/AMDMicrophoneContinuity.kext"
else
    echo "NOTE: No AMDMicrophoneContinuity.kext backup found in $BACKUP_DIR."
fi

echo "Rebuilding kernel extension cache..."
kextcache -i / 2>/dev/null || true

echo ""
echo "=== ROLLBACK COMPLETE — REBOOT NOW ==="
