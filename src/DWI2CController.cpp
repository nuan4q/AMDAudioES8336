//
//  DWI2CController.cpp
//  AMDAudioES8336
//

#include "DWI2CController.hpp"
#include "AMDAudioRegs.hpp"

DWI2CController::~DWI2CController()
{
    release();
}

UInt32 DWI2CController::readl(UInt32 offset)
{
    return *(const volatile UInt32*)(baseAddr + offset);
}

void DWI2CController::writel(UInt32 val, UInt32 offset)
{
    *(volatile UInt32*)(baseAddr + offset) = val;
}

bool DWI2CController::setEnabled(bool enable)
{
    writel(enable ? 1U : 0U, DW_IC_ENABLE);
    for (UInt32 i = 0; i < 200; i++) {
        UInt32 st = readl(DW_IC_ENABLE_STATUS);
        if ((st & 1U) == (enable ? 1U : 0U))
            return true;
        IODelay(25);
    }
    return false;
}

bool DWI2CController::waitBusIdle(UInt32 timeoutUs)
{
    UInt32 steps = (timeoutUs / 25U) + 1U;
    for (UInt32 i = 0; i < steps; i++) {
        UInt32 st = readl(DW_IC_STATUS);
        if ((st & DW_IC_STATUS_TFE) && !(st & DW_IC_STATUS_MST_ACTIVITY))
            return true;
        IODelay(25);
    }
    return false;
}

bool DWI2CController::init(UInt64 physAddr, UInt64 length, bool useFastMode)
{
    release();
    fastMode = useFastMode;

    busLock = IOLockAlloc();
    if (!busLock)
        return false;

    memDesc = IOMemoryDescriptor::withPhysicalAddress(
        (IOPhysicalAddress)physAddr, (IOByteCount)length, kIODirectionInOut
    );
    if (!memDesc) {
        AMDAUDIO_LOG("I2C: failed to create memory descriptor for 0x%llx", physAddr);
        release();
        return false;
    }

    memMap = memDesc->map(kIOMapInhibitCache);
    if (!memMap) {
        AMDAUDIO_LOG("I2C: failed to map MMIO 0x%llx", physAddr);
        release();
        return false;
    }

    baseAddr = memMap->getVirtualAddress();
    if (!baseAddr) {
        release();
        return false;
    }

    compType = readl(DW_IC_COMP_TYPE);
    if (compType != DW_IC_COMP_TYPE_VALUE) {
        AMDAUDIO_LOG("I2C: unexpected DW_IC_COMP_TYPE=0x%08x (expected 0x%08x)",
                     compType, DW_IC_COMP_TYPE_VALUE);
        release();
        return false;
    }

    initialized = true;
    AMDAUDIO_LOG("I2C: mapped DesignWare controller at 0x%llx (COMP_TYPE=0x%08x)",
                 physAddr, compType);
    return true;
}

void DWI2CController::release()
{
    initialized = false;
    baseAddr = 0;
    if (memMap) {
        memMap->release();
        memMap = nullptr;
    }
    if (memDesc) {
        memDesc->release();
        memDesc = nullptr;
    }
    if (busLock) {
        IOLockFree(busLock);
        busLock = nullptr;
    }
}

bool DWI2CController::configureTarget(UInt8 slaveAddr)
{
    if (!setEnabled(false))
        return false;

    // Mask interrupts during our polled transaction so VoodooI2C ISR does not race.
    writel(0U, DW_IC_INTR_MASK);
    (void)readl(DW_IC_CLR_INTR);

    // Preserve timing registers already tuned by BIOS/VoodooI2C; apply safe
    // AMD 150 MHz fallback timings only if uninitialized.
    if (readl(DW_IC_SS_SCL_HCNT) == 0 || readl(DW_IC_SS_SCL_LCNT) == 0) {
        writel(600U, DW_IC_SS_SCL_HCNT);
        writel(705U, DW_IC_SS_SCL_LCNT);
    }
    if (readl(DW_IC_FS_SCL_HCNT) == 0 || readl(DW_IC_FS_SCL_LCNT) == 0) {
        writel(90U, DW_IC_FS_SCL_HCNT);
        writel(195U, DW_IC_FS_SCL_LCNT);
    }
    if (readl(DW_IC_SDA_HOLD) == 0) {
        writel(45U, DW_IC_SDA_HOLD);
    }

    UInt32 con = DW_IC_CON_MASTER | DW_IC_CON_SLAVE_DISABLE | DW_IC_CON_RESTART_EN |
                 (fastMode ? DW_IC_CON_SPEED_FAST : DW_IC_CON_SPEED_STD);
    writel(con, DW_IC_CON);
    writel((UInt32)(slaveAddr & 0x7FU), DW_IC_TAR);

    if (!setEnabled(true))
        return false;

    (void)readl(DW_IC_CLR_TX_ABRT);
    (void)readl(DW_IC_CLR_STOP_DET);
    return true;
}

bool DWI2CController::writeReg(UInt8 slaveAddr, UInt8 reg, UInt8 val)
{
    if (!initialized || !busLock)
        return false;

    IOLockLock(busLock);
    bool ok = false;
    lastAbortSource = 0;

    UInt32 savedMask = readl(DW_IC_INTR_MASK);

    if (!configureTarget(slaveAddr))
        goto Done;

    // Drain any stale RX FIFO bytes
    for (UInt32 d = 0; d < 16 && (readl(DW_IC_STATUS) & DW_IC_STATUS_RFNE); d++)
        (void)readl(DW_IC_DATA_CMD);

    // Send register address then value with STOP
    writel((UInt32)reg, DW_IC_DATA_CMD);
    writel((UInt32)val | DW_IC_DATA_CMD_STOP, DW_IC_DATA_CMD);

    for (UInt32 i = 0; i < 400; i++) {
        UInt32 raw = readl(DW_IC_RAW_INTR_STAT);
        if (raw & DW_IC_INTR_TX_ABRT) {
            lastAbortSource = readl(DW_IC_TX_ABRT_SOURCE);
            (void)readl(DW_IC_CLR_TX_ABRT);
            goto Done;
        }
        if ((raw & DW_IC_INTR_STOP_DET) && (readl(DW_IC_STATUS) & DW_IC_STATUS_TFE)) {
            (void)readl(DW_IC_CLR_STOP_DET);
            ok = true;
            break;
        }
        IODelay(25);
    }

    waitBusIdle(2000);

Done:
    writel(savedMask, DW_IC_INTR_MASK);
    IOLockUnlock(busLock);
    return ok;
}

bool DWI2CController::readReg(UInt8 slaveAddr, UInt8 reg, UInt8* outVal)
{
    if (!initialized || !busLock || !outVal)
        return false;

    IOLockLock(busLock);
    bool ok = false;
    lastAbortSource = 0;

    UInt32 savedMask = readl(DW_IC_INTR_MASK);

    if (!configureTarget(slaveAddr))
        goto Done;

    for (UInt32 d = 0; d < 16 && (readl(DW_IC_STATUS) & DW_IC_STATUS_RFNE); d++)
        (void)readl(DW_IC_DATA_CMD);

    // Write register address, then repeated-start 1-byte READ with STOP
    writel((UInt32)reg, DW_IC_DATA_CMD);
    writel(DW_IC_DATA_CMD_READ | DW_IC_DATA_CMD_RESTART | DW_IC_DATA_CMD_STOP, DW_IC_DATA_CMD);

    for (UInt32 i = 0; i < 400; i++) {
        UInt32 raw = readl(DW_IC_RAW_INTR_STAT);
        if (raw & DW_IC_INTR_TX_ABRT) {
            lastAbortSource = readl(DW_IC_TX_ABRT_SOURCE);
            (void)readl(DW_IC_CLR_TX_ABRT);
            goto Done;
        }
        if (readl(DW_IC_STATUS) & DW_IC_STATUS_RFNE) {
            *outVal = (UInt8)(readl(DW_IC_DATA_CMD) & 0xFFU);
            ok = true;
            break;
        }
        IODelay(25);
    }

    waitBusIdle(2000);

Done:
    writel(savedMask, DW_IC_INTR_MASK);
    IOLockUnlock(busLock);
    return ok;
}

bool DWI2CController::updateBits(UInt8 slaveAddr, UInt8 reg, UInt8 mask, UInt8 val)
{
    UInt8 cur = 0;
    if (!readReg(slaveAddr, reg, &cur))
        return false;
    UInt8 next = (UInt8)((cur & ~mask) | (val & mask));
    if (next == cur)
        return true;
    return writeReg(slaveAddr, reg, next);
}

bool DWI2CController::probeAddress(UInt8 slaveAddr)
{
    UInt8 val = 0;
    return readReg(slaveAddr, ES8316_RESET, &val);
}
