# AMDAudioES8336.kext

[![Latest Release](https://img.shields.io/github/v/release/nuan4q/AMDAudioES8336?style=flat-square)](https://github.com/nuan4q/AMDAudioES8336/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/nuan4q/AMDAudioES8336/total?style=flat-square)](https://github.com/nuan4q/AMDAudioES8336/releases)
[![macOS](https://img.shields.io/badge/macOS-15%20Sequoia%20%7C%2026%20Tahoe-blue?style=flat-square)](https://github.com/nuan4q/AMDAudioES8336/releases)
[![License: MIT](https://img.shields.io/badge/License-MIT-green?style=flat-square)](LICENSE)

Native macOS `IOAudioDevice` kernel driver for **AMD Ryzen ACP3x (Renoir / Lucienne, PCI `1022:15E2`) + Everest `ES8336` (`ESSX8336`)** I2S audio codecs and **AMD PDM Digital Microphones** on Hackintosh laptops (where `AppleALC` does not support I2S/ACP).

Supports **Built-in Speakers**, **3.5 mm Headphones / AUX Auto-Switch**, **Hardware DAC Volume**, **Idle Power Down**, **Hardware S3 Sleep/Wake**, and **Built-in PDM Digital Microphone** in a single unified kext.

---

## Verified Laptops & macOS Versions

| Laptop Model | CPU / Platform | macOS Version | Status |
| :--- | :--- | :--- | :--- |
| **HUAWEI MateBook (`BOM-WXX9`)** | AMD Ryzen 5 5500U (Lucienne) | macOS Sequoia `15.8.5` (`24H350`) | **Fully Verified** (Speakers, 3.5 mm AUX, DMIC, S3 Sleep/Wake) |
| **HUAWEI MateBook D14 (`NbM-WDQ9`)** | AMD Ryzen 5 5500U (Lucienne) | macOS Tahoe `26.4` | **Confirmed Working** (Speakers) |

> Should also work (or be easily tunable via `boot-args`) on other **AMD Renoir / Lucienne (`4500U / 4600H / 4700U / 5300U / 5500U / 5700U`)** laptops with **ACP3x (`1022:15E2`) + Everest `ES8336` (`ESSX8336`)** such as Huawei MateBook D14/D15/14 AMD and Honor MagicBook AMD.

---

## Features (`v2.1.3`)

- **Built-in Speakers** (`AMD Built-in Speakers (ES8336)`, ACP3x `I2S_SP` TX, 48 kHz 2ch 16-bit)
- **Balanced MacBook-Like Volume Curve (`-54..0 dB`)** — hardware DAC volume (`ES8316_DAC_VOLL/VOLR` `0x33`/`0x34`) + soft ramp (`DAC_SET1 = 0x20`), quiet at 1 tick and responsive across the entire slider
- **Adaptive Speaker DSP** — High-Pass `~100 Hz` + Soft Limiter + adaptive loudness boost (`0 dB` below `40%`, ramping smoothly to `+6 dB` at `100%`; full bypass on `Headphones`)
- **3.5 mm Headphones / AUX Auto-Switch** — `ES8316_GPIO_FLAG` (`0x4F`) polling with debounce + make-before-break GPIO routing (`0x24`/`0x26` unplugged → `0x20` plugged)
- **Independent Volume & Mute Memory** — separate volume and mute state remembered for `Internal Speakers` vs `Headphones`
- **Idle Power Down** — puts ES8336 analog output into low-power standby after `3 s` of silence while keeping jack detection active (`ES8336StandbyActive = Yes`)
- **Clean Standby Wake & Stream Start** — re-applies cached DAC attenuation & mixer routing on every standby exit (no volume blast or muffled glitches)
- **Built-in Digital Microphone** (`AMD Digital Microphone`, PDM/DMIC, 48 kHz 2ch 32-bit, high-pass + soft limiter)
- **Runtime ACPI `_CRS` Discovery** — reads `IOACPIPlane:/_SB/I2CD/I2SC@0` (`ESSX8336`) for I2C address and `GpioIo` pins automatically
- **Hardware S3 Sleep / Wake Restore** — mutes PA on sleep and restores ACP3x ATU, PTEs, FCH clock, ES8336 registers, DAC volume, and jack state on wake

---

## Quick Install (Prebuilt Release)

1. Download **`AMDAudioES8336-v2.1.3.kext.zip`** from [**Releases**](https://github.com/nuan4q/AMDAudioES8336/releases/latest) and unzip it.
2. Install `AMDAudioES8336.kext` to `/Library/Extensions/` (do **not** place it in `EFI/OC/Kexts/` — see below):
   ```bash
   sudo rm -rf /Library/Extensions/AMDAudioES8336.kext
   sudo cp -R AMDAudioES8336.kext /Library/Extensions/
   sudo chown -R root:wheel /Library/Extensions/AMDAudioES8336.kext
   sudo chmod -R 755 /Library/Extensions/AMDAudioES8336.kext
   sudo kmutil install --volume-root / --update-all --check-rebuild
   ```
   *(Or if you cloned this repo, simply run `sudo ./Scripts/install.sh`.)*
3. Open **System Settings → Privacy & Security → Security → Details…**, allow **`AMDAudioES8336`**, and **reboot**.
4. Verify with `./Scripts/check.sh` or `ioreg -rn AMDAudioDevice -d 2`.

> **Note:** Remove `AppleALC.kext` (and `alcid=...`) if you don't need HDA/HDMI audio, and remove `AMDMicrophoneContinuity.kext` to avoid conflicts on PCI `1022:15E2`.

---

## Why `/Library/Extensions/` (AuxKC) Instead of `EFI/OC/Kexts/`?

On macOS Sequoia (`15.x`) and Tahoe (`26.x`), `com.apple.iokit.IOAudioFamily` resides inside **SystemKC** rather than **BootKC**, and has no standalone binary under `/System/Library/Extensions/IOAudioFamily.kext/Contents/MacOS/`. OpenCore injects kexts into BootKC only, so `IOAudioFamily`-based drivers must be installed into `/Library/Extensions/` (Auxiliary Kernel Collection).

---

## Hardware Architecture (`BOM-WXX9` Reference)

| Component | Value |
| :--- | :--- |
| Audio Coprocessor | AMD ACP3x `1022:15E2 rev 0x01` (`ACP_PIN_CONFIG = 4`) |
| I2C Controller | DesignWare `I2CD` (`AMDI0010`, `0xFEDC5000`, `400 kHz`) |
| Codec | Everest `ES8336` (`ESSX8336`) at I2C `0x10` (I2S Master / `CBP_CFP`, `48 MHz` MCLK → `24 MHz`) |
| Speaker PA GPIO | AMD Kerncz `GPIO 31` (active-high) |
| Headphone GPIO | AMD Kerncz `GPIO 30` (active-low) |
| Jack Detect Register | `ES8316_GPIO_FLAG` (`0x4F`), bit 2 `HP_NOT_INSERTED` (`0x24`/`0x26` out / `0x20` in) |

---

## Build from Source

```bash
git clone https://github.com/nuan4q/AMDAudioES8336.git
cd AMDAudioES8336
git clone --depth=1 https://github.com/acidanthera/MacKernelSDK.git
make clean && make all && make verify
```

Requirements: Xcode command-line toolchain (`clang++`) and `MacKernelSDK`.

---

## Diagnostic & Override `boot-args`

| Flag | Effect |
| :--- | :--- |
| `-amdaudiooff` | Completely disables the driver in `probe()` (emergency bypass) |
| `-es8336off` | Disables speaker/headphone output only (keeps PDM mic active) |
| `es8336boost=<0..12>` | Sets max adaptive speaker boost in dB at 100% volume (default `6`, `0 dB` below `40%`) |
| `-es8336nodsp` | Disables speaker High-Pass, adaptive boost, and soft limiter |
| `-es8336noidle` | Disables 3-second Idle Power Down standby |
| `-es8336nojd` | Disables 3.5 mm jack polling (forces `Internal Speakers` only) |
| `-es8336jdinv` | Inverts `ES8316_GPIO_FLAG_HP_NOT_INSERTED` polarity |
| `es8336jdpoll=<ms>` | Sets jack polling interval (`100..2000`, default `250`; use `1000` for lower idle wakeups) |
| `-es8336swvol` | Falls back to pure software volume curve (v1 behavior) |
| `es8336addr=0x10` / `0x11` | Overrides I2C slave address |
| `es8336spk=<pin>` / `es8336hp=<pin>` | Overrides speaker / headphone GPIO pin |
| `-es8336inv` | Inverts speaker PA GPIO polarity (active-low instead of active-high) |
| `-es8336hphigh` | Sets headphone GPIO polarity to active-high (default: active-low for `BOM-WXX9`) |
| `es8336mclk=12` | Switches codec clock dividers to `12.288 MHz` MCLK (default: `48 MHz`) |
| `-es8336nofchclk` | Prevents modifying AMD FCH `0xFED80E40` (`OSCOUT1`) |

---

## License

MIT License — see [LICENSE](LICENSE).
