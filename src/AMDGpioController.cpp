//
//  AMDGpioController.cpp
//  AMDAudioES8336
//

#include "AMDGpioController.hpp"
#include "AMDAudioRegs.hpp"

AMDGpioController::~AMDGpioController()
{
    release();
}

UInt32 AMDGpioController::readGpio(UInt32 pin)
{
    if (!gpioBase || pin >= 256)
        return 0xFFFFFFFFU;
    return *(const volatile UInt32*)(gpioBase + (pin * 4U));
}

void AMDGpioController::writeGpio(UInt32 pin, UInt32 val)
{
    if (!gpioBase || pin >= 256)
        return;
    *(volatile UInt32*)(gpioBase + (pin * 4U)) = val;
}

bool AMDGpioController::setPinOutput(UInt32 pin, bool high)
{
    if (!gpioBase || pin >= 256)
        return false;

    UInt32 reg = readGpio(pin);
    if (reg == 0xFFFFFFFFU)
        return false;

    reg |= AMD_GPIO_OUTPUT_ENABLE_BIT;
    if (high)
        reg |= AMD_GPIO_OUTPUT_VALUE_BIT;
    else
        reg &= ~AMD_GPIO_OUTPUT_VALUE_BIT;

    writeGpio(pin, reg);
    return true;
}

bool AMDGpioController::init(SInt32 speakerPin, bool speakerActiveLow,
                             SInt32 headphonePin, bool headphoneActiveLow)
{
    release();

    spkPin = speakerPin;
    spkActiveLow = speakerActiveLow;
    hpPin = headphonePin;
    hpActiveLow = headphoneActiveLow;

    gpioDesc = IOMemoryDescriptor::withPhysicalAddress(
        (IOPhysicalAddress)AMD_GPIO_PHYS_ADDR,
        (IOByteCount)AMD_GPIO_MMIO_SIZE,
        kIODirectionInOut
    );
    if (!gpioDesc) {
        AMDAUDIO_LOG("GPIO: failed to allocate descriptor for 0x%llx", AMD_GPIO_PHYS_ADDR);
        return false;
    }

    gpioMap = gpioDesc->map(kIOMapInhibitCache);
    if (!gpioMap) {
        AMDAUDIO_LOG("GPIO: failed to map 0x%llx", AMD_GPIO_PHYS_ADDR);
        release();
        return false;
    }

    gpioBase = gpioMap->getVirtualAddress();
    if (!gpioBase) {
        release();
        return false;
    }

    if (spkPin >= 0 && spkPin < 256) {
        spkOrigReg = readGpio((UInt32)spkPin);
        spkSaved = (spkOrigReg != 0xFFFFFFFFU);
        AMDAUDIO_LOG("GPIO: speaker pin=%d (active-%s) orig=0x%08x",
                     (int)spkPin, spkActiveLow ? "low" : "high", spkOrigReg);
    }

    if (hpPin >= 0 && hpPin < 256) {
        hpOrigReg = readGpio((UInt32)hpPin);
        hpSaved = (hpOrigReg != 0xFFFFFFFFU);
        AMDAUDIO_LOG("GPIO: headphone pin=%d (active-%s) orig=0x%08x",
                     (int)hpPin, hpActiveLow ? "low" : "high", hpOrigReg);
    }

    // Map AMD FCH MISC block for OSCOUT1 48 MHz clock inspection/enable
    fchDesc = IOMemoryDescriptor::withPhysicalAddress(
        (IOPhysicalAddress)AMD_FCH_MISC_PHYS_ADDR,
        (IOByteCount)AMD_FCH_MISC_MMIO_SIZE,
        kIODirectionInOut
    );
    if (fchDesc) {
        fchMap = fchDesc->map(kIOMapInhibitCache);
        if (fchMap)
            fchBase = fchMap->getVirtualAddress();
    }

    initialized = true;
    return true;
}

void AMDGpioController::release()
{
    if (initialized) {
        if (spkSaved && spkPin >= 0 && spkPin < 256)
            writeGpio((UInt32)spkPin, spkOrigReg);
        if (hpSaved && hpPin >= 0 && hpPin < 256)
            writeGpio((UInt32)hpPin, hpOrigReg);
        if (fchClkModified && fchBase)
            *(volatile UInt32*)(fchBase + AMD_FCH_MISCCLKCNTL1) = fchClkOrig;
    }

    initialized = false;
    spkSaved = false;
    hpSaved = false;
    fchClkModified = false;
    gpioBase = 0;
    fchBase = 0;

    if (gpioMap) { gpioMap->release(); gpioMap = nullptr; }
    if (gpioDesc) { gpioDesc->release(); gpioDesc = nullptr; }
    if (fchMap) { fchMap->release(); fchMap = nullptr; }
    if (fchDesc) { fchDesc->release(); fchDesc = nullptr; }
}

void AMDGpioController::setSpeakersEnabled(bool enabled)
{
    if (!initialized || spkPin < 0 || spkPin >= 256)
        return;
    bool level = spkActiveLow ? !enabled : enabled;
    setPinOutput((UInt32)spkPin, level);
}

void AMDGpioController::setHeadphonesEnabled(bool enabled)
{
    if (!initialized || hpPin < 0 || hpPin >= 256)
        return;
    bool level = hpActiveLow ? !enabled : enabled;
    setPinOutput((UInt32)hpPin, level);
}

bool AMDGpioController::ensureFch48MHzClock(bool allowModify, UInt32* outBefore, UInt32* outAfter)
{
    if (!fchBase)
        return false;

    UInt32 cur = *(const volatile UInt32*)(fchBase + AMD_FCH_MISCCLKCNTL1);
    if (outBefore) *outBefore = cur;
    if (outAfter) *outAfter = cur;

    if (cur == 0xFFFFFFFFU)
        return false;

    // On Renoir/Lucienne (non-Stoney, clk-fch.c), BIT(2) = OSCCLKENB enables 48 MHz OSCOUT1.
    if (allowModify && !(cur & AMD_FCH_OSCCLKENB_BIT)) {
        fchClkOrig = cur;
        UInt32 next = cur | AMD_FCH_OSCCLKENB_BIT;
        *(volatile UInt32*)(fchBase + AMD_FCH_MISCCLKCNTL1) = next;
        IODelay(1000);
        fchClkModified = true;
        UInt32 readback = *(const volatile UInt32*)(fchBase + AMD_FCH_MISCCLKCNTL1);
        if (outAfter) *outAfter = readback;
        AMDAUDIO_LOG("FCH: enabled OSCOUT1 48 MHz clock (0x%08x -> 0x%08x)", cur, readback);
    }

    return true;
}

UInt32 AMDGpioController::readPinReg(SInt32 pin)
{
    if (!initialized || pin < 0 || pin >= 256)
        return 0xFFFFFFFFU;
    return readGpio((UInt32)pin);
}
