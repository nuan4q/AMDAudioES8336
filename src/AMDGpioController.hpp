//
//  AMDGpioController.hpp
//  AMDAudioES8336
//
//  Safe AMD Kerncz GPIO (AMDI0030 @ 0xFED81500) + FCH MISC MCLK helper.
//

#ifndef AMDGpioController_hpp
#define AMDGpioController_hpp

#include <IOKit/IOMemoryDescriptor.h>
#include <libkern/OSTypes.h>

class AMDGpioController {
    IOMemoryDescriptor* gpioDesc = nullptr;
    IOMemoryMap* gpioMap = nullptr;
    IOVirtualAddress gpioBase = 0;

    IOMemoryDescriptor* fchDesc = nullptr;
    IOMemoryMap* fchMap = nullptr;
    IOVirtualAddress fchBase = 0;

    SInt32 spkPin = -1;
    bool spkActiveLow = false;
    UInt32 spkOrigReg = 0;
    bool spkSaved = false;

    SInt32 hpPin = -1;
    bool hpActiveLow = true; // BOM-WXX9: ES83XX_HP_ACTIVE_LOW
    UInt32 hpOrigReg = 0;
    bool hpSaved = false;

    UInt32 fchClkOrig = 0;
    bool fchClkModified = false;
    bool initialized = false;

    UInt32 readGpio(UInt32 pin);
    void writeGpio(UInt32 pin, UInt32 val);
    bool setPinOutput(UInt32 pin, bool high);

public:
    AMDGpioController() = default;
    ~AMDGpioController();

    bool init(SInt32 speakerPin, bool speakerActiveLow, SInt32 headphonePin, bool headphoneActiveLow);
    void release();

    bool isReady() const { return initialized; }

    void setSpeakersEnabled(bool enabled);
    void setHeadphonesEnabled(bool enabled);
    bool ensureFch48MHzClock(bool allowModify, UInt32* outBefore, UInt32* outAfter);

    UInt32 readPinReg(SInt32 pin);
    UInt32 getSpkOrigReg() const { return spkOrigReg; }
    UInt32 getHpOrigReg() const { return hpOrigReg; }
};

#endif /* AMDGpioController_hpp */
