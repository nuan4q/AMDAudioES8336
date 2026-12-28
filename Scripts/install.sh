#!/bin/bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
KEXT_SRC="$REPO_DIR/build/AMDAudioES8336.kext"
BACKUP_DIR="$REPO_DIR/backup"

if [ ! -d "$KEXT_SRC" ]; then
    echo "ERROR: $KEXT_SRC not found. Run 'make' in $REPO_DIR first." >&2
    exit 1
fi

if [ "$(id -u)" -ne 0 ]; then
    echo "Re-running with sudo..."
    exec sudo "$0" "$@"
fi

mkdir -p "$BACKUP_DIR"

# 1. Back up existing AMDMicrophoneContinuity.kext before removing it from /Library/Extensions
if [ -d "/Library/Extensions/AMDMicrophoneContinuity.kext" ]; then
    echo "Backing up /Library/Extensions/AMDMicrophoneContinuity.kext -> $BACKUP_DIR/"
    rm -rf "$BACKUP_DIR/AMDMicrophoneContinuity.kext"
    cp -R "/Library/Extensions/AMDMicrophoneContinuity.kext" "$BACKUP_DIR/"
    rm -rf "/Library/Extensions/AMDMicrophoneContinuity.kext"
fi

# Also remove any old AMDMicrophone.kext if present
if [ -d "/Library/Extensions/AMDMicrophone.kext" ]; then
    rm -rf "$BACKUP_DIR/AMDMicrophone.kext"
    cp -R "/Library/Extensions/AMDMicrophone.kext" "$BACKUP_DIR/"
    rm -rf "/Library/Extensions/AMDMicrophone.kext"
fi

# 2. Install AMDAudioES8336.kext with strict kernel ownership & permissions
echo "Installing AMDAudioES8336.kext -> /Library/Extensions/"
rm -rf "/Library/Extensions/AMDAudioES8336.kext"
cp -R "$KEXT_SRC" "/Library/Extensions/AMDAudioES8336.kext"
chown -R root:wheel "/Library/Extensions/AMDAudioES8336.kext"
chmod -R 755 "/Library/Extensions/AMDAudioES8336.kext"

echo ""
echo "=== DONE ==="
echo "Next steps:"
echo "  1. Open System Settings -> Privacy & Security -> Security -> Details..."
echo "  2. Enable 'AMDAudioES8336', enter password, and reboot."
echo "  3. After reboot run: $SCRIPT_DIR/check.sh"
echo "  4. To revert at any time: sudo $SCRIPT_DIR/rollback.sh"
