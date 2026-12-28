//
//  DWI2CController.hpp
//  AMDAudioES8336
//
//  Safe polled Synopsys DesignWare I2C controller for AMD I2CD (0xFEDC5000).
//

#ifndef DWI2CController_hpp
#define DWI2CController_hpp

#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOLocks.h>
#include <libkern/OSTypes.h>

class DWI2CController {
    IOMemoryDescriptor* memDesc = nullptr;
    IOMemoryMap* memMap = nullptr;
    IOVirtualAddress baseAddr = 0;
    IOLock* busLock = nullptr;

    UInt32 compType = 0;
    UInt32 lastAbortSource = 0;
    bool initialized = false;
    bool fastMode = true;

    UInt32 readl(UInt32 offset);
    void writel(UInt32 val, UInt32 offset);
    bool setEnabled(bool enable);
    bool waitBusIdle(UInt32 timeoutUs);
    bool configureTarget(UInt8 slaveAddr);

public:
    DWI2CController() = default;
    ~DWI2CController();

    bool init(UInt64 physAddr, UInt64 length, bool useFastMode = true);
    void release();

    bool isReady() const { return initialized; }
    UInt32 getCompType() const { return compType; }
    UInt32 getLastAbortSource() const { return lastAbortSource; }

    bool probeAddress(UInt8 slaveAddr);
    bool writeReg(UInt8 slaveAddr, UInt8 reg, UInt8 val);
    bool readReg(UInt8 slaveAddr, UInt8 reg, UInt8* outVal);
    bool updateBits(UInt8 slaveAddr, UInt8 reg, UInt8 mask, UInt8 val);
};

#endif /* DWI2CController_hpp */
