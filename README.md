# AMDAudioES8336.kext

Unified macOS `IOAudioDevice` driver for **HUAWEI MateBook (`BOM-WXX9`, AMD Ryzen 5 5500U / Lucienne, ACP3x `1022:15E2 rev 0x01`, Everest `ES8336`)**.

## Status (v2.1.1 — Verified on macOS Sequoia `15.8.5` / `24H350`)

- **Built-in Speakers** (`AMD Built-in Speakers (ES8336)`, ACP3x `I2S_SP` TX, 48 kHz 2ch 16-bit) — **Working**
- **Adaptive Speaker DSP** — High-Pass `~100 Hz` + Soft Limiter + adaptive loudness boost (`0 dB` below `70%`, ramping smoothly to `+6 dB` at `100%`; full bypass on `Headphones`) — **Verified**
- **3.5 mm Headphones / AUX Auto-Switch** (`ES8316_GPIO_FLAG` `0x4F` polling with debounce + make-before-break GPIO routing) — **Verified** (`0x24`/`0x26` unplugged → `0x20` plugged)
- **Hardware DAC Volume + Soft Ramp** (`ES8316_DAC_VOLL/VOLR` `0x33`/`0x34`, linear dB range `0..-72 dB`, `DAC_SET1 = 0x20`) — **Verified**
- **Independent Volume & Mute Memory** — separate volume (`60%` / `35%`) and mute state for `Internal Speakers` and `Headphones`
- **Idle Power Down** — puts ES8336 analog output into low-power standby after `3 s` of silence while keeping jack detection active — **Verified** (`ES8336StandbyActive = Yes`)
- **Output Selector (`IOAudioSelectorControl`)** — exposes `Internal Speakers` / `Headphones` in CoreAudio
- **Built-in Digital Microphone** (`AMD Digital Microphone (Ryzen 5500U)`, PDM/DMIC, 48 kHz 2ch 32-bit, high-pass + soft limiter + wrap-crossing timestamp) — **Working**
- **Runtime ACPI `_CRS` Discovery** — reads `IOACPIPlane:/_SB/I2CD/I2SC@0` (`ESSX8336`) for I2C address and `GpioIo` pins
- **Sleep / Wake Restore** — `performPowerStateChange()` mutes PA on sleep and restores ACP3x ATU, PTEs, FCH clock, ES8336 registers, DAC volume, and jack state on wake

## Verified Hardware (`HUAWEI MateBook BOM-WXX9`)

| Component | Value |
| :--- | :--- |
| Audio Coprocessor | AMD ACP3x `1022:15E2 rev 0x01` (`ACP_PIN_CONFIG = 4`) |
| I2C Controller | DesignWare `I2CD` (`AMDI0010`, `0xFEDC5000`, `400 kHz`) |
| Codec | Everest `ES8336` at I2C `0x10` (I2S Master / `CBP_CFP`, `48 MHz` MCLK → `24 MHz`) |
| Speaker PA GPIO | AMD Kerncz `GPIO 31` (active-high) |
| Headphone GPIO | AMD Kerncz `GPIO 30` (active-low) |
| Jack Detect Register | `ES8316_GPIO_FLAG` (`0x4F`), bit 2 `HP_NOT_INSERTED` (`0x24`/`0x26` out / `0x20` in) |

## Why `/Library/Extensions/` (AuxKC) Instead of `EFI/OC/Kexts/`?

On macOS Sequoia (`15.8.5`), `com.apple.iokit.IOAudioFamily` resides inside **SystemKC** (`0x14e9f000`) rather than **BootKC**, and has no standalone binary under `/System/Library/Extensions/IOAudioFamily.kext/Contents/MacOS/`. OpenCore injects kexts into BootKC only, so `IOAudioFamily`-based drivers must be installed into `/Library/Extensions/` (Auxiliary Kernel Collection).

## Build & Verify

```bash
git clone --depth=1 https://github.com/acidanthera/MacKernelSDK.git
make clean && make all && make verify
```

Requirements: Xcode command-line toolchain (`clang++`) and `MacKernelSDK`.

## Install / Check / Rollback

```bash
# Install to /Library/Extensions/ (backs up AMDMicrophoneContinuity.kext automatically)
sudo ./Scripts/install.sh
```
1. Open **System Settings → Privacy & Security → Security → Details…**
2. Enable **`AMDAudioES8336`**, enter your password, and **reboot**.
3. Run the silent diagnostic check:
   ```bash
   ./Scripts/check.sh
   ```
4. Rollback options:
   ```bash
   sudo ./Scripts/rollback.sh --v2   # restore AMDAudioES8336 v2.0.0
   sudo ./Scripts/rollback.sh --v1   # restore AMDAudioES8336 v1.0.0
   sudo ./Scripts/rollback.sh        # restore original AMDMicrophoneContinuity.kext
   ```

## Diagnostic & Override `boot-args`

| Flag | Effect |
| :--- | :--- |
| `-amdaudiooff` | Completely disables the driver in `probe()` (emergency bypass) |
| `-es8336off` | Disables speaker/headphone output only (keeps PDM mic active) |
| `es8336boost=<0..12>` | Sets max adaptive speaker boost in dB at 100% volume (default `6`, `0 dB` below `70%`) |
| `-es8336nodsp` | Disables speaker High-Pass, adaptive boost, and soft limiter |
| `-es8336noidle` | Disables 3-second Idle Power Down standby |
| `-es8336nojd` | Disables 3.5 mm jack polling (forces `Internal Speakers` only) |
| `-es8336jdinv` | Inverts `ES8316_GPIO_FLAG_HP_NOT_INSERTED` polarity |
| `es8336jdpoll=<ms>` | Sets jack polling interval (`100..2000`, default `250`) |
| `-es8336swvol` | Falls back to pure software volume curve (v1 behavior) |
| `es8336addr=0x10` / `0x11` | Overrides I2C slave address |
| `es8336spk=<pin>` / `es8336hp=<pin>` | Overrides speaker / headphone GPIO pin |
| `-es8336inv` | Inverts speaker PA GPIO polarity (active-low instead of active-high) |
| `-es8336hphigh` | Sets headphone GPIO polarity to active-high (default: active-low for `BOM-WXX9`) |
| `es8336mclk=12` | Switches codec clock dividers to `12.288 MHz` MCLK (default: `48 MHz`) |
| `-es8336nofchclk` | Prevents modifying AMD FCH `0xFED80E40` (`OSCOUT1`) |

## License

MIT License — see [LICENSE](LICENSE).
