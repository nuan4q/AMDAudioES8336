#!/bin/bash
set -euo pipefail

echo "=== 1. LOADED KEXTS ==="
kmutil showloaded 2>/dev/null | grep -iE "AMDAudioES8336|AMDMicrophone|NootedRed|AirPortRTW|RealtekUVCFix|AppleALC" || true

echo ""
echo "=== 2. MACOS AUDIO DEVICES ==="
system_profiler SPAudioDataType 2>/dev/null | grep -E "^\s{8}[^ ]|Default|Channels|SampleRate|Transport" || true

echo ""
echo "=== 3. AMDAudioDevice IOREG DIAGNOSTICS ==="
ioreg -r -c AMDAudioDevice -l -w0 2>/dev/null | grep -iE "AMDAudio|ACP|I2C|ES8336|GPIO|FchMisc|Speaker|MicDMA|Spk|Jack|OutputMode|HWVolume|DacVol|GpioFlag|Standby|Boost|DSP|LdoCtl|IcalVol|HpMixVol" || echo "AMDAudioDevice not found in IORegistry!"

echo ""
echo "=== 4. AMDSpeakerEngine & AMDMicEngine ==="
ioreg -r -c AMDSpeakerEngine -l -w0 2>/dev/null | grep -iE "Description|SampleRate|Spk|State|Offset" | head -n 20 || true
ioreg -r -c AMDMicEngine -l -w0 2>/dev/null | grep -iE "Description|SampleRate|Mic|State|Offset" | head -n 20 || true
