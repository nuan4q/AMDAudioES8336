//
//  AMDAudioDevice.hpp
//  AMDAudioES8336
//
//  Unified IOAudioDevice owning AMD ACP3x (1022:15E2 rev 0x01):
//   - PDM / DMIC Capture  (AMDMicEngine)
//   - I2S_SP Playback     (AMDSpeakerEngine -> DesignWare I2CD -> ES8336 -> AMD GPIO PA)
//

#ifndef AMDAudioDevice_hpp
#define AMDAudioDevice_hpp

#include "AMDGpioController.hpp"
#include "DWI2CController.hpp"
#include "ES8336Codec.hpp"

#include <IOKit/audio/IOAudioDevice.h>

class AMDMicEngine;
class AMDSpeakerEngine;
class IOInterruptEventSource;
class IOTimerEventSource;
class IOPCIDevice;

struct ACPICodecResources {
    bool crsFound = false;
    UInt8 i2cAddr = 0;
    UInt32 i2cSpeed = 400000;
    SInt32 spkGpioPin = -1;
    SInt32 hpGpioPin = -1;
};

class AMDAudioDevice : public IOAudioDevice {
    OSDeclareDefaultStructors(AMDAudioDevice);

    IOPCIDevice* pciDevice = nullptr;
    IOMemoryMap* baseAddrMap = nullptr;
    IOVirtualAddress baseAddr = 0;
    IOInterruptEventSource* irqEventSource = nullptr;
    IOTimerEventSource* jackTimer = nullptr;
    IOTimerEventSource* idlePowerTimer = nullptr;

    // Engines
    AMDMicEngine* micEngine = nullptr;
    AMDSpeakerEngine* spkEngine = nullptr;

    // DMA buffers (completely disjoint PTE offsets and ACP memory windows)
    IOBufferMemoryDescriptor* micDmaDesc = nullptr;
    bool micDmaPrepared = false;
    IOBufferMemoryDescriptor* spkDmaDesc = nullptr;
    bool spkDmaPrepared = false;

    // Codec / I2C / GPIO subsystems
    DWI2CController i2cCtrl;
    AMDGpioController gpioCtrl;
    ES8336Codec es8336;
    ACPICodecResources acpiRes {};
    bool speakerSubsysReady = false;

    // Active stream flags & DMA telemetry
    bool micRunning = false;
    bool spkRunning = false;
    bool activeHeadphones = false;
    bool pendingHeadphones = false;
    UInt32 jackDebounceCount = 0;
    UInt8 lastJackFlags = 0;

    UInt64 micStartByteCount = 0;
    UInt64 micLastLoopCount = 0;
    UInt64 micIrqCount = 0;
    UInt64 micTimestampCount = 0;
    UInt64 micMissedLoopCount = 0;

    UInt64 spkStartByteCount = 0;
    UInt64 spkLastLoopCount = 0;
    UInt64 spkIrqCount = 0;
    UInt64 spkTimestampCount = 0;
    UInt64 spkMissedLoopCount = 0;

    // Boot-arg configurable options
    bool disableSpeakers = false;
    bool disableJackDetect = false;
    bool invertJackDetect = false;
    bool useHardwareVolume = true;
    bool enableSpeakerDSP = true;
    bool disableIdlePowerDown = false;
    UInt32 speakerBoostDb = 6;
    UInt32 idlePowerDelayMs = 30000;
    bool use48MHzMclk = true;
    bool spkGpioActiveLow = false;
    bool hpGpioActiveLow = true; // BOM-WXX9: ES83XX_HP_ACTIVE_LOW
    bool allowFchClkModify = true;
    UInt32 jackPollMs = 250;
    UInt8 overrideI2cAddr = 0;
    SInt32 overrideSpkPin = -1;
    SInt32 overrideHpPin = -1;

    UInt32 readl(UInt32 reg);
    void writel(UInt32 val, UInt32 reg);

    IOReturn powerOn();
    IOReturn powerOff();
    IOReturn reset();
    void configureATU();
    void programDMAPTEs(IOBufferMemoryDescriptor* desc, UInt32 pteByteOffset);
    void updateInterruptMasks();

    void parseBootArgs();
    void discoverCodecResourcesFromACPI();
    bool initSpeakerSubsystem();
    void publishDiagnostics();

    int findMSIInterruptTypeIndex();
    void interruptHandler();
    static void interruptOccurred(OSObject* owner, IOInterruptEventSource* src, int intCount);
    void pollJackState(bool immediate);
    static void jackTimerFired(OSObject* owner, IOTimerEventSource* sender);
    static void idlePowerTimerFired(OSObject* owner, IOTimerEventSource* sender);

public:
    IOService* probe(IOService* provider, SInt32* score) override;
    bool initHardware(IOService* provider) override;
    void stop(IOService* provider) override;
    void free() override;
    IOReturn performPowerStateChange(IOAudioDevicePowerState oldPowerState,
                                     IOAudioDevicePowerState newPowerState,
                                     UInt32* microsecondsUntilComplete) override;

    // Mic engine helpers
    void* getMicDMABuffer();
    UInt64 getMicByteCount();
    UInt64 getMicRelativeByteCount();
    IOReturn startMicDMA(UInt32 bufferSize, UInt32 periodSize);
    IOReturn stopMicDMA();

    // Speaker engine helpers
    void* getSpeakerDMABuffer();
    UInt64 getSpeakerByteCount();
    UInt64 getSpeakerRelativeByteCount();
    IOReturn startSpeakerDMA(UInt32 bufferSize, UInt32 periodSize, bool initiallyMuted);
    IOReturn stopSpeakerDMA();
    void setSpeakerHardwareMute(bool muted);
    void setSpeakerHardwareVolume(SInt32 percent);
    void setSpeakerOutputRoute(bool useHeadphones, bool muted);
};

#endif /* AMDAudioDevice_hpp */
