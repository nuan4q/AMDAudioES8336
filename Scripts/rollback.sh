#!/bin/bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
BACKUP_DIR="$REPO_DIR/backup"
BACKUP_V1_KEXT="$REPO_DIR/backup-v1/AMDAudioES8336-v1.0.0.kext"
BACKUP_V2_KEXT="$REPO_DIR/backup-v2/AMDAudioES8336-v2.0.0.kext"

MODE="mic"
if [ "${1:-}" = "--v1" ]; then
    MODE="v1"
elif [ "${1:-}" = "--v2" ]; then
    MODE="v2"
fi

if [ "$(id -u)" -ne 0 ]; then
    echo "Re-running with sudo..."
    exec sudo "$0" "$@"
fi

if [ "$MODE" = "v1" ]; then
    if [ ! -d "$BACKUP_V1_KEXT" ]; then
        echo "ERROR: v1 backup not found at $BACKUP_V1_KEXT" >&2
        exit 1
    fi
    echo "Restoring AMDAudioES8336 v1.0.0 -> /Library/Extensions/AMDAudioES8336.kext..."
    rm -rf "/Library/Extensions/AMDAudioES8336.kext"
    cp -R "$BACKUP_V1_KEXT" "/Library/Extensions/AMDAudioES8336.kext"
    chown -R root:wheel "/Library/Extensions/AMDAudioES8336.kext"
    chmod -R 755 "/Library/Extensions/AMDAudioES8336.kext"
elif [ "$MODE" = "v2" ]; then
    if [ ! -d "$BACKUP_V2_KEXT" ]; then
        echo "ERROR: v2 backup not found at $BACKUP_V2_KEXT" >&2
        exit 1
    fi
    echo "Restoring AMDAudioES8336 v2.0.0 -> /Library/Extensions/AMDAudioES8336.kext..."
    rm -rf "/Library/Extensions/AMDAudioES8336.kext"
    cp -R "$BACKUP_V2_KEXT" "/Library/Extensions/AMDAudioES8336.kext"
    chown -R root:wheel "/Library/Extensions/AMDAudioES8336.kext"
    chmod -R 755 "/Library/Extensions/AMDAudioES8336.kext"
else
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
fi

echo "Rebuilding kernel extension cache..."
kextcache -i / 2>/dev/null || true

echo ""
echo "=== ROLLBACK COMPLETE ($MODE) — REBOOT NOW ==="
