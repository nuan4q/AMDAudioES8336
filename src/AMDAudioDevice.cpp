//
//  AMDAudioDevice.cpp
//  AMDAudioES8336
//

#include "AMDAudioDevice.hpp"
#include "AMDAudioRegs.hpp"
#include "AMDMicEngine.hpp"
#include "AMDSpeakerEngine.hpp"

#include <IOKit/IOInterruptEventSource.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/acpi/IOACPIPlatformDevice.h>
#include <IOKit/pci/IOPCIDevice.h>
#include <pexpert/pexpert.h>

#define super IOAudioDevice

OSDefineMetaClassAndStructors(AMDAudioDevice, IOAudioDevice);

UInt32 AMDAudioDevice::readl(UInt32 reg)
{
    return *(const volatile UInt32*)(baseAddr + reg - ACP_PHY_BASE_ADDRESS);
}

void AMDAudioDevice::writel(UInt32 val, UInt32 reg)
{
    *(volatile UInt32*)(baseAddr + reg - ACP_PHY_BASE_ADDRESS) = val;
}

IOReturn AMDAudioDevice::powerOn()
{
    UInt32 val = readl(ACP_PGFSM_STATUS);
    if (val == ACP_POWERED_ON)
        return kIOReturnSuccess;

    if ((val & ACP_PGFSM_STATUS_MASK) != ACP_POWER_ON_IN_PROGRESS)
        writel(ACP_PGFSM_CNTL_POWER_ON_MASK, ACP_PGFSM_CONTROL);

    for (UInt32 timeout = 0; timeout < 500; timeout++) {
        val = readl(ACP_PGFSM_STATUS);
        if (val == ACP_POWERED_ON)
            return kIOReturnSuccess;
        IODelay(5);
    }
    return kIOReturnTimeout;
}

IOReturn AMDAudioDevice::powerOff()
{
    writel(ACP_PGFSM_CNTL_POWER_OFF_MASK, ACP_PGFSM_CONTROL);
    for (UInt32 timeout = 0; timeout < 500; timeout++) {
        UInt32 val = readl(ACP_PGFSM_STATUS);
        if ((val & ACP_PGFSM_STATUS_MASK) == ACP_POWERED_OFF)
            return kIOReturnSuccess;
        IODelay(5);
    }
    return kIOReturnTimeout;
}

IOReturn AMDAudioDevice::reset()
{
    writel(0x1U, ACP_SOFT_RESET);
    for (UInt32 timeout = 0; timeout < 500; timeout++) {
        if (readl(ACP_SOFT_RESET) & ACP_SOFT_RESET_DONE_MASK)
            break;
        IODelay(5);
    }
    writel(0x0U, ACP_SOFT_RESET);
    for (UInt32 timeout = 0; timeout < 500; timeout++) {
        if (readl(ACP_SOFT_RESET) == 0)
            return kIOReturnSuccess;
        IODelay(5);
    }
    return kIOReturnTimeout;
}

void AMDAudioDevice::configureATU()
{
    // Matches Linux acp-platform.c config_pte_for_stream() for rn_rsrc
    writel((ACP_SRAM_PTE_OFFSET + ACP_ATU_GRP1_OFFSET) | (UInt32)BIT(31),
           ACP_AXI2AXI_ATU_BASE_ADDR_GRP_1);
    writel(ACP_PAGE_SIZE_4K_ENABLE, ACP_AXI2AXI_ATU_PAGE_SIZE_GRP_1);

    writel((ACP_SRAM_PTE_OFFSET + ACP_ATU_GRP2_OFFSET) | (UInt32)BIT(31),
           ACP_AXI2AXI_ATU_BASE_ADDR_GRP_2);
    writel(ACP_PAGE_SIZE_4K_ENABLE, ACP_AXI2AXI_ATU_PAGE_SIZE_GRP_2);

    writel(ACP_SRAM_PTE_OFFSET | (UInt32)BIT(31),
           ACP_AXI2AXI_ATU_BASE_ADDR_GRP_5);
    writel(ACP_PAGE_SIZE_4K_ENABLE, ACP_AXI2AXI_ATU_PAGE_SIZE_GRP_5);

    writel(0x1U, ACP_AXI2AXI_ATU_CTRL);
}

void AMDAudioDevice::programDMAPTEs(IOBufferMemoryDescriptor* desc, UInt32 pteByteOffset)
{
    if (!desc)
        return;

    UInt32 val = pteByteOffset;
    IOByteCount offset = 0;
    const IOByteCount length = desc->getLength();

    while (offset < length) {
        IOByteCount segLen = 0;
        addr64_t phys = desc->getPhysicalSegment(offset, &segLen);
        if (!phys || !segLen)
            break;

        UInt32 low = (UInt32)(phys & 0xFFFFFFFFULL);
        UInt32 high = (UInt32)(phys >> 32) | (UInt32)BIT(31);

        writel(low, ACP_SCRATCH_REG_BASE + val);
        writel(high, ACP_SCRATCH_REG_BASE + val + 4);

        offset += ACP_DMA_PAGE_SIZE;
        val += 8;
    }
}

void AMDAudioDevice::updateInterruptMasks()
{
    UInt32 mask = 0;
    if (micRunning)
        mask |= ACP_PDM_DMA_INTR_MASK;
    if (spkRunning)
        mask |= ACP_I2S_SP_TX_INTR_MASK;

    if (mask != 0) {
        writel(0x1U, ACP_EXTERNAL_INTR_ENB);
        writel(mask, ACP_EXTERNAL_INTR_CNTL);
    } else {
        writel(0x0U, ACP_EXTERNAL_INTR_CNTL);
        writel(ACP_EXT_INTR_STAT_CLEAR_MASK, ACP_EXTERNAL_INTR_STAT);
        writel(0x0U, ACP_EXTERNAL_INTR_ENB);
    }
}

void AMDAudioDevice::parseBootArgs()
{
    UInt32 tmp = 0;

    if (PE_parse_boot_argn("-es8336off", &tmp, sizeof(tmp)))
        disableSpeakers = true;
    if (PE_parse_boot_argn("-es8336nojd", &tmp, sizeof(tmp)))
        disableJackDetect = true;
    if (PE_parse_boot_argn("-es8336jdinv", &tmp, sizeof(tmp)))
        invertJackDetect = true;
    if (PE_parse_boot_argn("-es8336swvol", &tmp, sizeof(tmp)))
        useHardwareVolume = false;
    if (PE_parse_boot_argn("-es8336nodsp", &tmp, sizeof(tmp)))
        enableSpeakerDSP = false;
    if (PE_parse_boot_argn("-es8336noidle", &tmp, sizeof(tmp)))
        disableIdlePowerDown = true;
    if (PE_parse_boot_argn("es8336boost", &tmp, sizeof(tmp))) {
        speakerBoostDb = (tmp <= 12) ? tmp : 12;
    }
    if (PE_parse_boot_argn("es8336jdpoll", &tmp, sizeof(tmp))) {
        if (tmp >= 100 && tmp <= 2000)
            jackPollMs = tmp;
    }
    if (PE_parse_boot_argn("-es8336inv", &tmp, sizeof(tmp)))
        spkGpioActiveLow = true;
    if (PE_parse_boot_argn("-es8336hphigh", &tmp, sizeof(tmp)))
        hpGpioActiveLow = false;
    if (PE_parse_boot_argn("-es8336nofchclk", &tmp, sizeof(tmp)))
        allowFchClkModify = false;

    if (PE_parse_boot_argn("es8336addr", &tmp, sizeof(tmp)) && tmp <= 0x7F)
        overrideI2cAddr = (UInt8)tmp;
    if (PE_parse_boot_argn("es8336spk", &tmp, sizeof(tmp)) && tmp < 256)
        overrideSpkPin = (SInt32)tmp;
    if (PE_parse_boot_argn("es8336hp", &tmp, sizeof(tmp)) && tmp < 256)
        overrideHpPin = (SInt32)tmp;
    if (PE_parse_boot_argn("es8336mclk", &tmp, sizeof(tmp)))
        use48MHzMclk = (tmp != 12);
}

void AMDAudioDevice::discoverCodecResourcesFromACPI()
{
    acpiRes = {};

    IORegistryEntry* entry = IORegistryEntry::fromPath("IOACPIPlane:/_SB/I2CD/I2SC@0");
    if (!entry) {
        OSDictionary* match = IOService::nameMatching("ESSX8336");
        if (match) {
            entry = IOService::copyMatchingService(match);
            match->release();
        }
    }

    if (!entry) {
        AMDAUDIO_LOG("ACPI: ESSX8336 node not found; will use BOM-WXX9 defaults");
        return;
    }

    IOACPIPlatformDevice* acpiDev = OSDynamicCast(IOACPIPlatformDevice, entry);
    if (!acpiDev) {
        entry->release();
        return;
    }

    OSObject* crsObj = nullptr;
    if (acpiDev->evaluateObject("_CRS", &crsObj) == kIOReturnSuccess && crsObj) {
        OSData* crsData = OSDynamicCast(OSData, crsObj);
        if (crsData && crsData->getLength() > 0) {
            const UInt8* b = (const UInt8*)crsData->getBytesNoCopy();
            const UInt32 total = crsData->getLength();
            UInt32 pos = 0;
            UInt32 gpioIoCount = 0;

            acpiRes.crsFound = true;

            while (pos < total) {
                UInt8 tag = b[pos];
                if ((tag & 0x80) == 0) {
                    // Small resource descriptor
                    UInt32 len = (UInt32)(tag & 0x07);
                    if (tag == 0x79) // End Tag
                        break;
                    pos += 1 + len;
                    continue;
                }

                // Large resource descriptor (3-byte header: tag + 16-bit LE length)
                if (pos + 3 > total)
                    break;
                UInt32 payloadLen = (UInt32)b[pos + 1] | ((UInt32)b[pos + 2] << 8);
                if (pos + 3 + payloadLen > total)
                    break;

                if (tag == 0x8E && payloadLen >= 15) {
                    // Generic Serial Bus Connection Descriptor (ACPI 6.4 §6.4.3.8.2)
                    UInt8 busType = b[pos + 5];
                    if (busType == 0x01) { // I2C
                        UInt32 speed = (UInt32)b[pos + 12] |
                                       ((UInt32)b[pos + 13] << 8) |
                                       ((UInt32)b[pos + 14] << 16) |
                                       ((UInt32)b[pos + 15] << 24);
                        UInt16 addr = (UInt16)((UInt16)b[pos + 16] | ((UInt16)b[pos + 17] << 8));
                        if (addr > 0 && addr <= 0x7F) {
                            acpiRes.i2cAddr = (UInt8)addr;
                            acpiRes.i2cSpeed = speed;
                            AMDAUDIO_LOG("ACPI _CRS: I2C slave=0x%02x speed=%u Hz",
                                         acpiRes.i2cAddr, (unsigned)acpiRes.i2cSpeed);
                        }
                    }
                } else if (tag == 0x8C && payloadLen >= 20) {
                    // GPIO Connection Descriptor (ACPI 6.4 §6.4.3.8.1)
                    UInt8 connType = b[pos + 4];
                    if (connType == 0x01) { // GpioIo (Linux ACPI_GPIO_QUIRK_ONLY_GPIOIO)
                        UInt16 pinTableOff = (UInt16)((UInt16)b[pos + 14] | ((UInt16)b[pos + 15] << 8));
                        if (pinTableOff + 2 <= 3 + payloadLen) {
                            UInt16 pin = (UInt16)((UInt16)b[pos + pinTableOff] |
                                         ((UInt16)b[pos + pinTableOff + 1] << 8));
                            if (gpioIoCount == 0) {
                                acpiRes.spkGpioPin = (SInt32)pin;
                                AMDAUDIO_LOG("ACPI _CRS: GpioIo[0] speakers-enable pin=%u", pin);
                            } else if (gpioIoCount == 1) {
                                acpiRes.hpGpioPin = (SInt32)pin;
                                AMDAUDIO_LOG("ACPI _CRS: GpioIo[1] headphone-enable pin=%u", pin);
                            }
                            gpioIoCount++;
                        }
                    }
                }

                pos += 3 + payloadLen;
            }
        }
        crsObj->release();
    }

    entry->release();
}

bool AMDAudioDevice::initSpeakerSubsystem()
{
    if (disableSpeakers) {
        AMDAUDIO_LOG("Speakers disabled via -es8336off");
        return false;
    }

    discoverCodecResourcesFromACPI();

    UInt8 targetI2cAddr = overrideI2cAddr ? overrideI2cAddr : acpiRes.i2cAddr;
    SInt32 targetSpkPin = (overrideSpkPin >= 0) ? overrideSpkPin
                         : (acpiRes.spkGpioPin >= 0 ? acpiRes.spkGpioPin : 31);
    SInt32 targetHpPin  = (overrideHpPin >= 0) ? overrideHpPin : acpiRes.hpGpioPin;
    bool fastMode       = (acpiRes.i2cSpeed == 0 || acpiRes.i2cSpeed > 100000);

    // 1. Initialize GPIO + verify/enable 48 MHz FCH MCLK before talking to ES8336
    if (gpioCtrl.init(targetSpkPin, spkGpioActiveLow, targetHpPin, hpGpioActiveLow)) {
        UInt32 fchBefore = 0, fchAfter = 0;
        if (gpioCtrl.ensureFch48MHzClock(allowFchClkModify, &fchBefore, &fchAfter)) {
            setProperty("FchMiscClkBefore", fchBefore, 32);
            setProperty("FchMiscClkAfter", fchAfter, 32);
        }
        // Keep speakers and headphones off during codec init to prevent pop
        gpioCtrl.setSpeakersEnabled(false);
        gpioCtrl.setHeadphonesEnabled(false);
    }

    // 2. Initialize DesignWare I2CD (0xFEDC5000)
    if (!i2cCtrl.init(AMD_I2CD_PHYS_ADDR, AMD_I2CD_MMIO_SIZE, fastMode)) {
        AMDAUDIO_LOG("Speakers: I2CD init failed; continuing with microphone only");
        return false;
    }

    // 3. Probe & initialize ES8336 codec
    if (!es8336.init(&i2cCtrl, targetI2cAddr, use48MHzMclk)) {
        AMDAUDIO_LOG("Speakers: ES8336 init failed; continuing with microphone only");
        return false;
    }

    // 4. Allocate speaker TX DMA buffer (32 KB = 8 x 4KB pages)
    spkDmaDesc = IOBufferMemoryDescriptor::inTaskWithOptions(
        kernel_task, kIODirectionOut, AMDSpeakerEngine::kBufferSize
    );
    if (!spkDmaDesc)
        return false;
    if (spkDmaDesc->prepare(kIODirectionOut) != kIOReturnSuccess)
        return false;
    spkDmaPrepared = true;
    bzero(spkDmaDesc->getBytesNoCopy(), AMDSpeakerEngine::kBufferSize);

    // 5. Program Speaker TX PTEs at offset 0x000 (completely disjoint from Mic 0x400)
    programDMAPTEs(spkDmaDesc, ACP_SRAM_SP_PB_PTE_OFFSET);
    writel(0x1U, ACP_AXI2AXI_ATU_CTRL);

    // 6. Create & activate AMDSpeakerEngine
    spkEngine = new AMDSpeakerEngine;
    if (!spkEngine || !spkEngine->init(this, useHardwareVolume, enableSpeakerDSP, speakerBoostDb)) {
        if (spkEngine) { spkEngine->release(); spkEngine = nullptr; }
        return false;
    }

    if (activateAudioEngine(spkEngine) != kIOReturnSuccess) {
        spkEngine->release();
        spkEngine = nullptr;
        return false;
    }

    // 7. Initial jack state check + optional polling timer & idle power-down timer
    IOWorkLoop* wl = getWorkLoop();
    if (!disableJackDetect) {
        pollJackState(true);
        if (wl) {
            jackTimer = IOTimerEventSource::timerEventSource(
                this, &AMDAudioDevice::jackTimerFired
            );
            if (jackTimer && wl->addEventSource(jackTimer) == kIOReturnSuccess) {
                jackTimer->setTimeoutMS(jackPollMs);
                AMDAUDIO_LOG("Jack detect: polling ES8316_GPIO_FLAG every %u ms (inv=%d)",
                             (unsigned)jackPollMs, invertJackDetect ? 1 : 0);
            } else if (jackTimer) {
                jackTimer->release();
                jackTimer = nullptr;
            }
        }
    } else {
        AMDAUDIO_LOG("Jack detect: disabled via -es8336nojd");
    }

    if (!disableIdlePowerDown && wl) {
        idlePowerTimer = IOTimerEventSource::timerEventSource(
            this, &AMDAudioDevice::idlePowerTimerFired
        );
        if (idlePowerTimer && wl->addEventSource(idlePowerTimer) == kIOReturnSuccess) {
            idlePowerTimer->setTimeoutMS(idlePowerDelayMs);
        } else if (idlePowerTimer) {
            idlePowerTimer->release();
            idlePowerTimer = nullptr;
        }
    }

    AMDAUDIO_LOG("Speakers: AMDSpeakerEngine activated (ES8336 @ 0x%02x, spkGpio=%d, hpGpio=%d, hwVol=%d, boost=%udB, dsp=%d)",
                 es8336.getAddress(), (int)targetSpkPin, (int)targetHpPin,
                 useHardwareVolume ? 1 : 0, (unsigned)speakerBoostDb, enableSpeakerDSP ? 1 : 0);
    return true;
}

void AMDAudioDevice::publishDiagnostics()
{
    setProperty("AMDAudioES8336Version", AMDAUDIO_VERSION);
    setProperty("ACPPinConfig", readl(ACP_I2S_PIN_CONFIG), 32);
    setProperty("ACPICRSFound", acpiRes.crsFound);
    setProperty("ACPII2CAddr", (UInt32)acpiRes.i2cAddr, 32);
    setProperty("ACPII2CSpeed", acpiRes.i2cSpeed, 32);
    setProperty("ACPISpkGpioPin", (UInt32)(acpiRes.spkGpioPin >= 0 ? acpiRes.spkGpioPin : 0xFFFF), 32);
    setProperty("ACPIHpGpioPin", (UInt32)(acpiRes.hpGpioPin >= 0 ? acpiRes.hpGpioPin : 0xFFFF), 32);

    setProperty("I2CDReady", i2cCtrl.isReady());
    setProperty("I2CDCompType", i2cCtrl.getCompType(), 32);
    setProperty("I2CDLastAbort", i2cCtrl.getLastAbortSource(), 32);

    const ES8336Diagnostics& d = es8336.getDiagnostics();
    setProperty("ES8336ProbeOK", d.probeOk);
    setProperty("ES8336InitOK", d.initOk);
    setProperty("ES8336DetectedAddr", (UInt32)d.slaveAddr, 32);
    setProperty("ES8336Reg01_ClkSw", (UInt32)d.reg01_clksw, 32);
    setProperty("ES8336Reg06_DacDiv1", (UInt32)d.reg06_dacdiv1, 32);
    setProperty("ES8336Reg07_DacDiv2", (UInt32)d.reg07_dacdiv2, 32);
    setProperty("ES8336Reg09_SerData1", (UInt32)d.reg09_serdata1, 32);
    setProperty("ES8336Reg0B_SerDataDac", (UInt32)d.reg0b_serdataDac, 32);
    setProperty("ES8336Reg0C_VmidSel", (UInt32)d.reg0c_vmidsel, 32);
    setProperty("ES8336Reg14_HpMixSw", (UInt32)d.reg14_hpmixSwitch, 32);
    setProperty("ES8336Reg16_HpMixVol", (UInt32)d.reg16_hpmixVol, 32);
    setProperty("ES8336Reg17_CphpOutEn", (UInt32)d.reg17_cphpOuten, 32);
    setProperty("ES8336Reg18_CphpIcalVol", (UInt32)d.reg18_cphpIcalVol, 32);
    setProperty("ES8336Reg1B_LdoCtl", (UInt32)d.reg1b_cphpLdoctl, 32);
    setProperty("ES8336Reg30_DacSet1", (UInt32)d.reg30_dacSet1, 32);
    setProperty("ES8336Reg33_DacVolL", (UInt32)d.reg33_dacVolL, 32);
    setProperty("ES8336Reg34_DacVolR", (UInt32)d.reg34_dacVolR, 32);
    setProperty("ES8336Reg4F_GpioFlag", (UInt32)d.reg4f_gpioFlag, 32);
    setProperty("ES8336HWVolumeMode", useHardwareVolume);
    setProperty("ES8336DSPEnabled", enableSpeakerDSP);
    setProperty("ES8336SpeakerBoostDb", speakerBoostDb, 32);
    setProperty("ES8336StandbyActive", es8336.isStandby());
    setProperty("ES8336JackDetectEnabled", !disableJackDetect);
    setProperty("ES8336JackInserted", activeHeadphones);
    setProperty("ES8336OutputMode", activeHeadphones ? "Headphones" : "Internal Speakers");

    setProperty("SpeakerSubsystemReady", speakerSubsysReady);
    if (gpioCtrl.isReady()) {
        setProperty("PAGpioOrigReg", gpioCtrl.getSpkOrigReg(), 32);
        setProperty("HPGpioOrigReg", gpioCtrl.getHpOrigReg(), 32);
    }
}

int AMDAudioDevice::findMSIInterruptTypeIndex()
{
    int source = 0;
    for (int index = 0;; index++) {
        int interruptType = 0;
        if (pciDevice->getInterruptType(index, &interruptType) != kIOReturnSuccess)
            break;
        if (interruptType & kIOInterruptTypePCIMessaged) {
            source = index;
            break;
        }
    }
    return source;
}

void AMDAudioDevice::interruptHandler()
{
    UInt32 stat = readl(ACP_EXTERNAL_INTR_STAT);
    if (!stat)
        return;

    // 1. PDM Microphone RX DMA interrupt (BIT 16)
    if (stat & BIT(ACP_PDM_DMA_STAT_BIT)) {
        writel((UInt32)BIT(ACP_PDM_DMA_STAT_BIT), ACP_EXTERNAL_INTR_STAT);
        micIrqCount++;
        if (micRunning && micEngine) {
            UInt64 bytes = getMicRelativeByteCount();
            UInt64 loopCount = bytes / AMDMicEngine::kBufferSize;
            if (loopCount > micLastLoopCount) {
                if (loopCount > micLastLoopCount + 1)
                    micMissedLoopCount += loopCount - micLastLoopCount - 1;
                micLastLoopCount = loopCount;
                micTimestampCount++;
                micEngine->takeTimeStamp();
            }
        }
    }

    // 2. I2S_SP Speaker TX DMA interrupt (BIT 28 = I2S_TX_THRESHOLD(20))
    if (stat & BIT(ACP_I2S_SP_TX_STAT_BIT)) {
        writel((UInt32)BIT(ACP_I2S_SP_TX_STAT_BIT), ACP_EXTERNAL_INTR_STAT);
        spkIrqCount++;
        if (spkRunning && spkEngine) {
            UInt64 bytes = getSpeakerRelativeByteCount();
            UInt64 loopCount = bytes / AMDSpeakerEngine::kBufferSize;
            if (loopCount > spkLastLoopCount) {
                if (loopCount > spkLastLoopCount + 1)
                    spkMissedLoopCount += loopCount - spkLastLoopCount - 1;
                spkLastLoopCount = loopCount;
                spkTimestampCount++;
                spkEngine->takeTimeStamp();
            }
        }
    }
}

void AMDAudioDevice::interruptOccurred(OSObject* owner, IOInterruptEventSource* src, int intCount)
{
    AMDAudioDevice* that = OSDynamicCast(AMDAudioDevice, owner);
    if (that)
        that->interruptHandler();
}

IOService* AMDAudioDevice::probe(IOService* provider, SInt32* score)
{
    UInt32 off = 0;
    if (PE_parse_boot_argn("-amdaudiooff", &off, sizeof(off))) {
        AMDAUDIO_LOG("Disabled by -amdaudiooff boot-arg");
        return nullptr;
    }

    pciDevice = OSDynamicCast(IOPCIDevice, provider);
    if (!pciDevice)
        return nullptr;

    UInt8 rev = pciDevice->configRead8(kIOPCIConfigRevisionID);
    if (rev != 0x01) {
        AMDAUDIO_LOG("Unsupported ACP revision 0x%02x (only Renoir/Lucienne rev 0x01 supported)", rev);
        return nullptr;
    }

    return this;
}

bool AMDAudioDevice::initHardware(IOService* provider)
{
    if (!super::initHardware(provider))
        return false;

    parseBootArgs();

    setDeviceName("AMD ACP3x Audio (ES8336 + DMIC)");
    setDeviceShortName("AMD ACP3x Audio");
    setManufacturerName("AMD / Everest");
    setDeviceTransportType(kIOAudioDeviceTransportTypePCI);

    pciDevice->setBusMasterEnable(true);
    pciDevice->setIOEnable(true);
    pciDevice->setMemoryEnable(true);

    baseAddrMap = pciDevice->mapDeviceMemoryWithRegister(kIOPCIConfigBaseAddress0);
    if (!baseAddrMap)
        return false;

    baseAddr = baseAddrMap->getVirtualAddress();
    if (!baseAddr)
        return false;

    // Power on & reset ACP3x (matches Linux acp_init)
    if (powerOn() != kIOReturnSuccess)
        return false;
    writel(0x1U, ACP_CONTROL);
    if (reset() != kIOReturnSuccess)
        return false;

    // Clear interrupts before attaching ISR
    writel(ACP_EXT_INTR_STAT_CLEAR_MASK, ACP_EXTERNAL_INTR_STAT);
    writel(0x0U, ACP_EXTERNAL_INTR_CNTL);
    writel(0x0U, ACP_EXTERNAL_INTR_ENB);

    // Configure shared ATU windows (matches Linux rn_rsrc)
    configureATU();

    // Allocate & map PDM Mic DMA buffer (PTE offset 0x400 -> window 0x06080000)
    micDmaDesc = IOBufferMemoryDescriptor::inTaskWithOptions(
        kernel_task, kIODirectionIn, AMDMicEngine::kBufferSize
    );
    if (!micDmaDesc)
        return false;
    if (micDmaDesc->prepare(kIODirectionIn) != kIOReturnSuccess)
        return false;
    micDmaPrepared = true;
    bzero(micDmaDesc->getBytesNoCopy(), AMDMicEngine::kBufferSize);
    programDMAPTEs(micDmaDesc, ACP_SRAM_PDM_PTE_OFFSET);
    writel(0x1U, ACP_AXI2AXI_ATU_CTRL);

    // Attach shared MSI interrupt handler
    IOWorkLoop* wl = getWorkLoop();
    if (!wl)
        return false;

    irqEventSource = IOInterruptEventSource::interruptEventSource(
        this,
        (IOInterruptEventAction)&AMDAudioDevice::interruptOccurred,
        provider,
        findMSIInterruptTypeIndex()
    );
    if (!irqEventSource || wl->addEventSource(irqEventSource) != kIOReturnSuccess)
        return false;
    irqEventSource->enable();

    // Always create & activate Microphone Engine first (proven working)
    micEngine = new AMDMicEngine;
    if (!micEngine || !micEngine->init(this)) {
        if (micEngine) { micEngine->release(); micEngine = nullptr; }
        return false;
    }
    if (activateAudioEngine(micEngine) != kIOReturnSuccess) {
        micEngine->release();
        micEngine = nullptr;
        return false;
    }

    // Initialize ES8336 Speaker subsystem (graceful degradation: never fails whole kext)
    speakerSubsysReady = initSpeakerSubsystem();
    publishDiagnostics();

    AMDAUDIO_LOG("initHardware complete (mic=OK, speakers=%s)",
                 speakerSubsysReady ? "OK" : "FAILED/SKIPPED");
    return true;
}

void AMDAudioDevice::stop(IOService* provider)
{
    if (jackTimer) {
        jackTimer->cancelTimeout();
        IOWorkLoop* wl = getWorkLoop();
        if (wl)
            wl->removeEventSource(jackTimer);
    }
    if (idlePowerTimer) {
        idlePowerTimer->cancelTimeout();
        IOWorkLoop* wl = getWorkLoop();
        if (wl)
            wl->removeEventSource(idlePowerTimer);
    }

    stopSpeakerDMA();
    stopMicDMA();

    gpioCtrl.setSpeakersEnabled(false);
    gpioCtrl.setHeadphonesEnabled(false);
    es8336.powerDown();
    gpioCtrl.release();
    i2cCtrl.release();

    if (irqEventSource) {
        irqEventSource->disable();
        IOWorkLoop* wl = getWorkLoop();
        if (wl)
            wl->removeEventSource(irqEventSource);
    }

    if (baseAddr) {
        writel(ACP_EXT_INTR_STAT_CLEAR_MASK, ACP_EXTERNAL_INTR_STAT);
        writel(0x0U, ACP_EXTERNAL_INTR_CNTL);
        writel(0x0U, ACP_EXTERNAL_INTR_ENB);
        reset();
        writel(0x0U, ACP_CONTROL);
        powerOff();
    }

    super::stop(provider);
}

void AMDAudioDevice::free()
{
    if (micEngine) { micEngine->release(); micEngine = nullptr; }
    if (spkEngine) { spkEngine->release(); spkEngine = nullptr; }

    if (irqEventSource) { irqEventSource->release(); irqEventSource = nullptr; }
    if (jackTimer) { jackTimer->release(); jackTimer = nullptr; }
    if (idlePowerTimer) { idlePowerTimer->release(); idlePowerTimer = nullptr; }

    if (micDmaDesc) {
        if (micDmaPrepared) { micDmaDesc->complete(kIODirectionIn); micDmaPrepared = false; }
        micDmaDesc->release();
        micDmaDesc = nullptr;
    }
    if (spkDmaDesc) {
        if (spkDmaPrepared) { spkDmaDesc->complete(kIODirectionOut); spkDmaPrepared = false; }
        spkDmaDesc->release();
        spkDmaDesc = nullptr;
    }

    if (baseAddrMap) { baseAddrMap->release(); baseAddrMap = nullptr; }
    baseAddr = 0;

    super::free();
}

IOReturn AMDAudioDevice::performPowerStateChange(IOAudioDevicePowerState oldPowerState,
                                                 IOAudioDevicePowerState newPowerState,
                                                 UInt32* microsecondsUntilComplete)
{
    if (newPowerState == kIOAudioDeviceSleep) {
        if (jackTimer)
            jackTimer->cancelTimeout();
        if (idlePowerTimer)
            idlePowerTimer->cancelTimeout();
        if (speakerSubsysReady) {
            gpioCtrl.setSpeakersEnabled(false);
            gpioCtrl.setHeadphonesEnabled(false);
            es8336.setMute(true);
        }
        return kIOReturnSuccess;
    }

    if (oldPowerState == kIOAudioDeviceSleep && newPowerState != kIOAudioDeviceSleep) {
        AMDAUDIO_LOG("Resume from sleep: restoring ACP3x, ATU, and ES8336 state");
        if (pciDevice) {
            pciDevice->setBusMasterEnable(true);
            pciDevice->setIOEnable(true);
            pciDevice->setMemoryEnable(true);
        }
        if (baseAddr) {
            powerOn();
            writel(0x1U, ACP_CONTROL);
            reset();
            writel(ACP_EXT_INTR_STAT_CLEAR_MASK, ACP_EXTERNAL_INTR_STAT);
            writel(0x0U, ACP_EXTERNAL_INTR_CNTL);
            writel(0x0U, ACP_EXTERNAL_INTR_ENB);

            configureATU();
            if (micDmaDesc)
                programDMAPTEs(micDmaDesc, ACP_SRAM_PDM_PTE_OFFSET);
            if (spkDmaDesc)
                programDMAPTEs(spkDmaDesc, ACP_SRAM_SP_PB_PTE_OFFSET);
            writel(0x1U, ACP_AXI2AXI_ATU_CTRL);
        }

        if (speakerSubsysReady) {
            gpioCtrl.ensureFch48MHzClock(allowFchClkModify, nullptr, nullptr);
            gpioCtrl.setSpeakersEnabled(false);
            gpioCtrl.setHeadphonesEnabled(false);
            if (!es8336.init(&i2cCtrl, es8336.getAddress(), use48MHzMclk))
                AMDAUDIO_LOG("Resume: ES8336 re-init failed");
            if (useHardwareVolume && spkEngine)
                es8336.setOutputPercentVolume(spkEngine->getActiveVolume());
            if (!disableJackDetect) {
                pollJackState(true);
                if (jackTimer)
                    jackTimer->setTimeoutMS(jackPollMs);
            }
            publishDiagnostics();
        }
    }

    return kIOReturnSuccess;
}

// ============================================================================
// PDM Microphone DMA Control
// ============================================================================
void* AMDAudioDevice::getMicDMABuffer()
{
    return micDmaDesc ? micDmaDesc->getBytesNoCopy() : nullptr;
}

UInt64 AMDAudioDevice::getMicByteCount()
{
    UInt32 high = readl(ACP_WOV_RX_LINEARPOSITIONCNTR_HIGH);
    UInt32 low  = readl(ACP_WOV_RX_LINEARPOSITIONCNTR_LOW);
    return ((UInt64)high << 32) | (UInt64)low;
}

UInt64 AMDAudioDevice::getMicRelativeByteCount()
{
    UInt64 cur = getMicByteCount();
    return (cur >= micStartByteCount) ? (cur - micStartByteCount) : 0;
}

IOReturn AMDAudioDevice::startMicDMA(UInt32 bufferSize, UInt32 periodSize)
{
    if (!micDmaDesc)
        return kIOReturnNoDevice;

    bzero(micDmaDesc->getBytesNoCopy(), bufferSize);
    configureATU();
    programDMAPTEs(micDmaDesc, ACP_SRAM_PDM_PTE_OFFSET);

    writel(ACP_PDM_MEM_WINDOW_START, ACP_WOV_RX_RINGBUFADDR);
    writel(bufferSize, ACP_WOV_RX_RINGBUFSIZE);
    writel(periodSize, ACP_WOV_RX_INTR_WATERMARK_SIZE);
    writel(0x1U, ACP_AXI2AXI_ATU_CTRL);

    writel(0x0U, ACP_WOV_PDM_NO_OF_CHANNELS); // 2 channels
    writel(0x2U, ACP_WOV_PDM_DECIMATION_FACTOR); // decimation = 64 -> 48 kHz
    writel(0x1U, ACP_WOV_PDM_FIFO_FLUSH);

    // Enable PDM clock (0x07) & Ryzen 5500U hardware gain = 2
    writel(0x7U, ACP_WOV_CLK_CTRL);
    UInt32 misc = readl(ACP_WOV_MISC_CTRL);
    misc &= ~ACP_WOV_GAIN_CONTROL;
    misc |= (2U << ACP_WOV_GAIN_CONTROL_SHIFT) & ACP_WOV_GAIN_CONTROL;
    writel(misc, ACP_WOV_MISC_CTRL);

    micStartByteCount = getMicByteCount();
    micLastLoopCount = 0;
    micIrqCount = 0;
    micTimestampCount = 0;
    micMissedLoopCount = 0;
    micRunning = true;

    updateInterruptMasks();

    writel(0x1U, ACP_WOV_PDM_ENABLE);
    writel(0x1U, ACP_WOV_PDM_DMA_ENABLE);

    for (UInt32 t = 0; t < ACP_COUNTER; t++) {
        if ((readl(ACP_WOV_PDM_DMA_ENABLE) & 0x2U) == ACP_PDM_DMA_EN_STATUS)
            return kIOReturnSuccess;
        IODelay(5);
    }

    micRunning = false;
    updateInterruptMasks();
    return kIOReturnTimeout;
}

IOReturn AMDAudioDevice::stopMicDMA()
{
    if (!baseAddr)
        return kIOReturnSuccess;

    micRunning = false;
    updateInterruptMasks();

    if (readl(ACP_WOV_PDM_DMA_ENABLE) & 0x1U) {
        writel(0x0U, ACP_WOV_PDM_DMA_ENABLE);
        for (UInt32 t = 0; t < ACP_COUNTER; t++) {
            if (readl(ACP_WOV_PDM_DMA_ENABLE) == 0)
                break;
            IODelay(5);
        }
    }

    if (readl(ACP_WOV_PDM_ENABLE) & 0x1U)
        writel(0x0U, ACP_WOV_PDM_ENABLE);

    writel(0x1U, ACP_WOV_PDM_FIFO_FLUSH);

    setProperty("MicDMAInterruptCount", micIrqCount, 64);
    setProperty("MicDMATimestampCount", micTimestampCount, 64);
    setProperty("MicDMAMissedLoops", micMissedLoopCount, 64);
    return kIOReturnSuccess;
}

// ============================================================================
// I2S_SP Speaker TX DMA + ES8336 + PA GPIO Control
// ============================================================================
void* AMDAudioDevice::getSpeakerDMABuffer()
{
    return spkDmaDesc ? spkDmaDesc->getBytesNoCopy() : nullptr;
}

UInt64 AMDAudioDevice::getSpeakerByteCount()
{
    UInt32 high = readl(ACP_I2S_TX_LINEARPOSITIONCNTR_HIGH);
    UInt32 low  = readl(ACP_I2S_TX_LINEARPOSITIONCNTR_LOW);
    return ((UInt64)high << 32) | (UInt64)low;
}

UInt64 AMDAudioDevice::getSpeakerRelativeByteCount()
{
    UInt64 cur = getSpeakerByteCount();
    return (cur >= spkStartByteCount) ? (cur - spkStartByteCount) : 0;
}

IOReturn AMDAudioDevice::startSpeakerDMA(UInt32 bufferSize, UInt32 periodSize, bool initiallyMuted)
{
    if (!spkDmaDesc || !speakerSubsysReady)
        return kIOReturnNotReady;

    if (idlePowerTimer)
        idlePowerTimer->cancelTimeout();
    if (es8336.isStandby()) {
        es8336.setStandby(false);
        setProperty("ES8336StandbyActive", false);
    }

    bzero(spkDmaDesc->getBytesNoCopy(), bufferSize);

    // 1. Only configure codec clocks/routing if not already initialized (re-writing clocks
    //    on every stream start resets DAC volume and can glitch live audio / soft ramp).
    if (!es8336.isReady())
        es8336.configurePlayback48k16Bit();
    if (useHardwareVolume && spkEngine)
        setSpeakerHardwareVolume(spkEngine->getActiveVolume());

    // 2. Program ATU + PTEs at offset 0x000 and flush ATU TLB
    configureATU();
    programDMAPTEs(spkDmaDesc, ACP_SRAM_SP_PB_PTE_OFFSET);
    writel(0x1U, ACP_AXI2AXI_ATU_CTRL);

    // 3. Configure I2S_SP TX ring buffer, FIFO, and DMA size (exact Linux acp_i2s_prepare)
    writel(ACP_I2S_SP_TX_MEM_WINDOW_START, ACP_I2S_TX_RINGBUFADDR);
    writel(ACP_I2S_DMA_SIZE, ACP_I2S_TX_DMA_SIZE);
    writel(ACP_SRAM_PTE_OFFSET + ACP_SP_PB_FIFO_ADDR_OFFSET, ACP_I2S_TX_FIFOADDR);
    writel(ACP_I2S_FIFO_SIZE, ACP_I2S_TX_FIFOSIZE);
    writel(periodSize, ACP_I2S_TX_INTR_WATERMARK_SIZE);
    writel(bufferSize, ACP_I2S_TX_RINGBUFSIZE);

    // 4. Configure I2S_SP TX resolution = S16_LE (0x02 << 3)
    UInt32 iter = readl(ACP_I2STDM_ITER);
    iter &= ~ACP_I2STDM_ITER_SAMP_LEN_MASK;
    iter |= (ACP_I2STDM_XFER_RES_16BIT << 3);
    writel(iter, ACP_I2STDM_ITER);

    // 5. Unmute DAC and enable active output GPIO BEFORE starting I2S DMA & CoreAudio clock.
    //    DMA buffer is zero-filled and charge pump has already settled, eliminating start-of-sound
    //    DC pops and preventing IOSleep() skew between takeTimeStamp(false) and live DMA frames.
    if (!initiallyMuted) {
        gpioCtrl.setSpeakersEnabled(false);
        gpioCtrl.setHeadphonesEnabled(false);
        es8336.setMute(false);
        IOSleep(20);
        if (activeHeadphones)
            gpioCtrl.setHeadphonesEnabled(true);
        else
            gpioCtrl.setSpeakersEnabled(true);
        IOSleep(10);
    } else {
        es8336.setMute(true);
        gpioCtrl.setSpeakersEnabled(false);
        gpioCtrl.setHeadphonesEnabled(false);
    }

    // 6. Capture baseline & enable I2S_SP TX and I2S block (acp_i2s_trigger START)
    spkStartByteCount = getSpeakerByteCount();
    spkLastLoopCount = 0;
    spkIrqCount = 0;
    spkTimestampCount = 0;
    spkMissedLoopCount = 0;
    spkRunning = true;

    updateInterruptMasks();

    writel(iter | (UInt32)BIT(0), ACP_I2STDM_ITER);
    writel(0x1U, ACP_I2STDM_IER);

    setProperty("SpkITERReadback", readl(ACP_I2STDM_ITER), 32);
    setProperty("SpkIERReadback", readl(ACP_I2STDM_IER), 32);
    setProperty("SpkPAGpioActiveReg", gpioCtrl.readPinReg(
        (overrideSpkPin >= 0) ? overrideSpkPin : (acpiRes.spkGpioPin >= 0 ? acpiRes.spkGpioPin : 31)
    ), 32);

    return kIOReturnSuccess;
}

IOReturn AMDAudioDevice::stopSpeakerDMA()
{
    if (!baseAddr)
        return kIOReturnSuccess;

    // Mute speaker & headphone amplifiers first to prevent pop on stream stop
    gpioCtrl.setSpeakersEnabled(false);
    gpioCtrl.setHeadphonesEnabled(false);
    es8336.setMute(true);

    spkRunning = false;
    updateInterruptMasks();

    UInt32 iter = readl(ACP_I2STDM_ITER);
    if (iter & BIT(0)) {
        iter &= ~(UInt32)BIT(0);
        writel(iter, ACP_I2STDM_ITER);
    }
    if (!(readl(ACP_I2STDM_ITER) & BIT(0)) && !(readl(ACP_I2STDM_IRER) & BIT(0)))
        writel(0x0U, ACP_I2STDM_IER);

    setProperty("SpkDMAInterruptCount", spkIrqCount, 64);
    setProperty("SpkDMATimestampCount", spkTimestampCount, 64);
    setProperty("SpkDMAMissedLoops", spkMissedLoopCount, 64);
    setProperty("SpkLastRelativeBytes", getSpeakerRelativeByteCount(), 64);
    if (!disableIdlePowerDown && idlePowerTimer)
        idlePowerTimer->setTimeoutMS(idlePowerDelayMs);
    return kIOReturnSuccess;
}

void AMDAudioDevice::setSpeakerHardwareMute(bool muted)
{
    if (!speakerSubsysReady)
        return;
    if (muted) {
        gpioCtrl.setSpeakersEnabled(false);
        gpioCtrl.setHeadphonesEnabled(false);
        es8336.setMute(true);
    } else if (spkRunning) {
        setSpeakerOutputRoute(activeHeadphones, false);
    }
}

void AMDAudioDevice::setSpeakerHardwareVolume(SInt32 percent)
{
    if (!speakerSubsysReady || !useHardwareVolume)
        return;
    if (es8336.setOutputPercentVolume(percent)) {
        const ES8336Diagnostics& d = es8336.getDiagnostics();
        setProperty("ES8336Reg33_DacVolL", (UInt32)d.reg33_dacVolL, 32);
        setProperty("ES8336Reg34_DacVolR", (UInt32)d.reg34_dacVolR, 32);
    }
}

void AMDAudioDevice::setSpeakerOutputRoute(bool useHeadphones, bool muted)
{
    if (!speakerSubsysReady)
        return;

    // Make-before-break: always mute both amplifiers and DAC before switching route
    gpioCtrl.setSpeakersEnabled(false);
    gpioCtrl.setHeadphonesEnabled(false);
    es8336.setMute(true);

    activeHeadphones = useHeadphones;
    setProperty("ES8336JackInserted", activeHeadphones);
    setProperty("ES8336OutputMode", activeHeadphones ? "Headphones" : "Internal Speakers");

    if (!muted && spkRunning) {
        es8336.setMute(false);
        IOSleep(30); // Allow ES8336 output to settle before enabling amp/mux GPIO
        if (activeHeadphones)
            gpioCtrl.setHeadphonesEnabled(true);
        else
            gpioCtrl.setSpeakersEnabled(true);
    }
}

void AMDAudioDevice::pollJackState(bool immediate)
{
    if (!speakerSubsysReady || disableJackDetect)
        return;

    bool inserted = false;
    UInt8 flags = 0;
    if (!es8336.readHeadphoneJack(invertJackDetect, &inserted, &flags))
        return;

    if (flags != lastJackFlags) {
        lastJackFlags = flags;
        setProperty("ES8336Reg4F_GpioFlag", (UInt32)flags, 32);
    }

    if (immediate) {
        pendingHeadphones = inserted;
        jackDebounceCount = 0;
        if (inserted != activeHeadphones || !spkEngine) {
            AMDAUDIO_LOG("Jack detect (init): flags=0x%02x -> %s",
                         flags, inserted ? "Headphones" : "Internal Speakers");
            if (spkEngine)
                spkEngine->setActiveOutput(inserted, true);
            else
                activeHeadphones = inserted;
        }
        return;
    }

    if (inserted == activeHeadphones) {
        pendingHeadphones = inserted;
        jackDebounceCount = 0;
        return;
    }

    if (inserted != pendingHeadphones) {
        pendingHeadphones = inserted;
        jackDebounceCount = 1;
        return;
    }

    jackDebounceCount++;
    if (jackDebounceCount >= 2) {
        jackDebounceCount = 0;
        AMDAUDIO_LOG("Jack detect: switched to %s (flags=0x%02x)",
                     inserted ? "Headphones" : "Internal Speakers", flags);
        if (spkEngine)
            spkEngine->setActiveOutput(inserted, true);
        else
            setSpeakerOutputRoute(inserted, true);
    }
}

void AMDAudioDevice::jackTimerFired(OSObject* owner, IOTimerEventSource* sender)
{
    AMDAudioDevice* that = OSDynamicCast(AMDAudioDevice, owner);
    if (!that)
        return;
    that->pollJackState(false);
    if (sender && !that->disableJackDetect)
        sender->setTimeoutMS(that->jackPollMs);
}

void AMDAudioDevice::idlePowerTimerFired(OSObject* owner, IOTimerEventSource* sender)
{
    AMDAudioDevice* that = OSDynamicCast(AMDAudioDevice, owner);
    if (!that || that->spkRunning || !that->speakerSubsysReady)
        return;
    that->es8336.setStandby(true);
    that->setProperty("ES8336StandbyActive", true);
    AMDAUDIO_LOG("Idle power-down: ES8336 analog output in standby");
}
