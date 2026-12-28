# AMDAudioES8336.kext

Unified macOS `IOAudioDevice` driver for **HUAWEI MateBook (`BOM-WXX9`, AMD Ryzen 5 5500U / Lucienne, ACP3x `1022:15E2 rev 0x01`, Everest `ES8336`)**:

- **Input:** Built-in digital microphone (`AMD Digital Microphone (Ryzen 5500U)`, PDM/DMIC, 48 kHz, 2ch, high-pass + soft limiter + wrap-crossing timestamp).
- **Output:** Built-in speakers (`AMD Built-in Speakers (ES8336)`, ACP3x `I2S_SP` TX, 48 kHz, 2ch 16-bit, software/hardware volume + hardware mute + anti-pop PA GPIO delay).
- **Runtime ACPI `_CRS` discovery:** Parses `IOACPIPlane:/_SB/I2CD/I2SC@0` (`ESSX8336`) for the exact `I2cSerialBusV2` address and `GpioIo` speaker/headphone amplifier pins, with `boot-args` overrides.
- **Sleep / Wake support:** `performPowerStateChange()` safely mutes PA on sleep and restores ACP3x ATU, PTEs, FCH clock, and ES8336 registers on wake.

## Verified Hardware (`HUAWEI MateBook BOM-WXX9`, macOS Sequoia `15.8.5`)

| Component | Value |
| :--- | :--- |
| Audio Coprocessor | AMD ACP3x `1022:15E2 rev 0x01` (`ACP_PIN_CONFIG = 4`) |
| I2C Controller | DesignWare `I2CD` (`AMDI0010`, `0xFEDC5000`, `400 kHz`) |
| Codec | Everest `ES8336` at I2C `0x10` (I2S Master, `48 MHz` MCLK → `24 MHz`) |
| Speaker PA GPIO | AMD Kerncz `GPIO 31` (active-high) |
| Headphone GPIO | AMD Kerncz `GPIO 30` (active-low) |

## Build & Verify
```bash
git clone --depth=1 https://github.com/acidanthera/MacKernelSDK.git
make clean && make all && make verify
```

## Install / Check / Rollback
```bash
sudo ./Scripts/install.sh   # backs up AMDMicrophoneContinuity.kext & installs to /Library/Extensions/
./Scripts/check.sh          # prints loaded kexts, SPAudioDataType, and ES8336/I2C/GPIO/DMA ioreg telemetry
sudo ./Scripts/rollback.sh  # restores AMDMicrophoneContinuity.kext cleanly
```

## Diagnostic & Override `boot-args`
- `-amdaudiooff` — completely disables the driver in `probe()` (emergency bypass)
- `-es8336off` — disables speaker output only (keeps PDM mic active)
- `es8336addr=0x11` (or `0x10`) — overrides I2C slave address
- `es8336spk=<pin>` / `es8336hp=<pin>` — overrides speaker/headphone GPIO pin
- `-es8336inv` — inverts speaker PA GPIO polarity (active-low instead of active-high)
- `-es8336hphigh` — sets headphone GPIO polarity to active-high (default is active-low for `BOM-WXX9`)
- `es8336mclk=12` — switches codec clock dividers to 12.288 MHz MCLK (default: 48 MHz for `BOM-WXX9`)
- `-es8336nofchclk` — prevents touching AMD FCH `0xFED80E40` (`OSCOUT1`)
