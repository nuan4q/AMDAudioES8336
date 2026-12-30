//
//  ES8336Codec.hpp
//  AMDAudioES8336
//
//  Everest Semiconductor ES8336/ES8316 I2C codec controller for HUAWEI BOM-WXX9
//  (48 MHz MCLK, I2S Master / CBP_CFP, 48 kHz 16-bit stereo DAC -> HPOL/HPOR -> Speaker PA).
//

#ifndef ES8336Codec_hpp
#define ES8336Codec_hpp

#include "DWI2CController.hpp"
#include <libkern/OSTypes.h>

struct ES8336Diagnostics {
    UInt8 slaveAddr = 0;
    bool probeOk = false;
    bool initOk = false;
    UInt8 reg00_reset = 0;
    UInt8 reg01_clksw = 0;
    UInt8 reg06_dacdiv1 = 0;
    UInt8 reg07_dacdiv2 = 0;
    UInt8 reg09_serdata1 = 0;
    UInt8 reg0b_serdataDac = 0;
    UInt8 reg0c_vmidsel = 0;
    UInt8 reg14_hpmixSwitch = 0;
    UInt8 reg16_hpmixVol = 0;
    UInt8 reg17_cphpOuten = 0;
    UInt8 reg18_cphpIcalVol = 0;
    UInt8 reg1b_cphpLdoctl = 0;
    UInt8 reg30_dacSet1 = 0;
    UInt8 reg33_dacVolL = 0;
    UInt8 reg34_dacVolR = 0;
    UInt8 reg4f_gpioFlag = 0;
};

class ES8336Codec {
    DWI2CController* i2c = nullptr;
    UInt8 slaveAddr = 0;
    bool use48MHzMclk = true;
    bool initialized = false;
    bool inStandby = false;
    UInt8 currentAttenuation = 0x3A; // Safe default (-29 dB) until CoreAudio sets volume
    ES8336Diagnostics diag {};

    bool writeReg(UInt8 reg, UInt8 val);
    bool readReg(UInt8 reg, UInt8* outVal);
    bool updateBits(UInt8 reg, UInt8 mask, UInt8 val);
    void refreshDiagnostics();

public:
    ES8336Codec() = default;

    bool init(DWI2CController* i2cCtrl, UInt8 preferredAddr, bool mclk48MHz);
    bool configurePlayback48k16Bit();
    bool setMute(bool muted);
    bool setSoftRampEnabled(bool enabled);
    bool setHardwareVolume(UInt8 attenuation); // 0x00 = 0 dB (max), 0xC0 = -96 dB
    bool setOutputPercentVolume(SInt32 percent); // 0..100 integer perceptual curve
    bool readHeadphoneJack(bool invertPolarity, bool* outInserted, UInt8* outFlags);
    bool setStandby(bool standby);
    void powerDown();

    bool isReady() const { return initialized; }
    bool isStandby() const { return inStandby; }
    UInt8 getAddress() const { return slaveAddr; }
    const ES8336Diagnostics& getDiagnostics() const { return diag; }
};

#endif /* ES8336Codec_hpp */
