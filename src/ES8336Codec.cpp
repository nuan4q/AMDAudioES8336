//
//  ES8336Codec.cpp
//  AMDAudioES8336
//
//  Register sequence verified directly against Linux sound/soc/codecs/es8316.c
//  and sound/soc/amd/acp/acp3x-es83xx/acp3x-es83xx.c for HUAWEI BOM-WXX9:
//    - ES83XX_48_MHZ_MCLK (48,000,000 Hz -> halved to 24,000,000 Hz, LRCK div = 500)
//    - SND_SOC_DAIFMT_I2S | SND_SOC_DAIFMT_NB_NF | SND_SOC_DAIFMT_CBP_CFP (Codec Master)
//    - DAC -> Left/Right Headphone Mixer (0x88) -> HPOL/HPOR -> Speaker PA
//

#include "ES8336Codec.hpp"
#include "AMDAudioRegs.hpp"

bool ES8336Codec::writeReg(UInt8 reg, UInt8 val)
{
    return i2c && i2c->writeReg(slaveAddr, reg, val);
}

bool ES8336Codec::readReg(UInt8 reg, UInt8* outVal)
{
    return i2c && i2c->readReg(slaveAddr, reg, outVal);
}

bool ES8336Codec::updateBits(UInt8 reg, UInt8 mask, UInt8 val)
{
    return i2c && i2c->updateBits(slaveAddr, reg, mask, val);
}

void ES8336Codec::refreshDiagnostics()
{
    readReg(ES8316_RESET, &diag.reg00_reset);
    readReg(ES8316_CLKMGR_CLKSW, &diag.reg01_clksw);
    readReg(ES8316_CLKMGR_DACDIV1, &diag.reg06_dacdiv1);
    readReg(ES8316_CLKMGR_DACDIV2, &diag.reg07_dacdiv2);
    readReg(ES8316_SERDATA1, &diag.reg09_serdata1);
    readReg(ES8316_SERDATA_DAC, &diag.reg0b_serdataDac);
    readReg(ES8316_SYS_VMIDSEL, &diag.reg0c_vmidsel);
    readReg(ES8316_HPMIX_SWITCH, &diag.reg14_hpmixSwitch);
    readReg(ES8316_HPMIX_VOL, &diag.reg16_hpmixVol);
    readReg(ES8316_CPHP_OUTEN, &diag.reg17_cphpOuten);
    readReg(ES8316_CPHP_ICAL_VOL, &diag.reg18_cphpIcalVol);
    readReg(ES8316_CPHP_LDOCTL, &diag.reg1b_cphpLdoctl);
    readReg(ES8316_DAC_SET1, &diag.reg30_dacSet1);
    readReg(ES8316_DAC_VOLL, &diag.reg33_dacVolL);
    readReg(ES8316_DAC_VOLR, &diag.reg34_dacVolR);
    readReg(ES8316_GPIO_FLAG, &diag.reg4f_gpioFlag);
}

bool ES8336Codec::init(DWI2CController* i2cCtrl, UInt8 preferredAddr, bool mclk48MHz)
{
    i2c = i2cCtrl;
    use48MHzMclk = mclk48MHz;
    initialized = false;
    diag = {};

    if (!i2c || !i2c->isReady())
        return false;

    // Candidate order: preferred ACPI/boot-arg address first, then 0x10 and 0x11
    UInt8 candidates[3] = { preferredAddr, 0x10, 0x11 };
    for (UInt32 i = 0; i < 3; i++) {
        UInt8 addr = candidates[i];
        if (addr == 0)
            continue;
        if (i2c->probeAddress(addr)) {
            slaveAddr = addr;
            diag.slaveAddr = addr;
            diag.probeOk = true;
            AMDAUDIO_LOG("ES8336: responded on I2C address 0x%02x", addr);
            break;
        }
    }

    if (!diag.probeOk) {
        AMDAUDIO_LOG("ES8336: no ACK on preferred=0x%02x, 0x10, or 0x11 (abort=0x%08x)",
                     preferredAddr, i2c->getLastAbortSource());
        return false;
    }

    // Exact Linux es8316_probe() reset & bring-up sequence:
    if (!writeReg(ES8316_RESET, 0x3F))
        return false;
    IOSleep(6);

    if (!writeReg(ES8316_RESET, ES8316_RESET_CSM_ON))
        return false;
    IOSleep(30);

    // Mandatory vendor VMIDSEL write from es8316.c ("otherwise audio output is silent")
    if (!writeReg(ES8316_SYS_VMIDSEL, 0xFF))
        return false;
    if (!writeReg(ES8316_CLKMGR_ADCOSR, 0x32))
        return false;

    if (!configurePlayback48k16Bit())
        return false;

    // Enable DAC Soft Ramp (bit 4 inverted: 0 = enabled, 1 = disabled) & start muted
    setSoftRampEnabled(true);
    setMute(true);
    refreshDiagnostics();

    initialized = true;
    diag.initOk = true;
    AMDAUDIO_LOG("ES8336: initialized (addr=0x%02x, mclk=%s, reg01=0x%02x, reg09=0x%02x, reg14=0x%02x, reg17=0x%02x)",
                 slaveAddr, use48MHzMclk ? "48MHz" : "12.288MHz",
                 diag.reg01_clksw, diag.reg09_serdata1, diag.reg14_hpmixSwitch, diag.reg17_cphpOuten);
    return true;
}

bool ES8336Codec::configurePlayback48k16Bit()
{
    // 1. Clock Manager for 48 kHz:
    //    - 48 MHz MCLK (BOM-WXX9): MCLK_DIV=1 -> 24 MHz, LRCK_DIV = 24000000 / 48000 = 500 (0x01F4),
    //      BCLK_DIV = (500 / 4) / 16 = 7 (matches Linux es8316_pcm_hw_params).
    //    - 12.288 MHz MCLK: MCLK_DIV=0 -> 12.288 MHz, LRCK_DIV = 256 (0x0100),
    //      BCLK_DIV = (256 / 4) / 16 = 4.
    UInt8 clksw = ES8316_CLKMGR_CLKSW_MCLK_ON |
                  ES8316_CLKMGR_CLKSW_BCLK_ON |
                  ES8316_CLKMGR_CLKSW_CP_CLK_ON |
                  ES8316_CLKMGR_CLKSW_ADC_CLK_ON |
                  ES8316_CLKMGR_CLKSW_DAC_CLK_ON;

    UInt16 lrckDiv = 256;
    UInt8 bclkDiv = 4;
    if (use48MHzMclk) {
        clksw |= ES8316_CLKMGR_CLKSW_MCLK_DIV;
        lrckDiv = 500; // 0x01F4
        bclkDiv = 7;   // (500 / 4) / 16
    }

    if (!updateBits(ES8316_CLKMGR_CLKSW, 0xFC, clksw))
        return false;
    if (!updateBits(ES8316_CLKMGR_ADCDIV1, 0x0F, (UInt8)((lrckDiv >> 8) & 0x0F)))
        return false;
    if (!writeReg(ES8316_CLKMGR_ADCDIV2, (UInt8)(lrckDiv & 0xFF)))
        return false;
    if (!updateBits(ES8316_CLKMGR_DACDIV1, 0x0F, (UInt8)((lrckDiv >> 8) & 0x0F)))
        return false;
    if (!writeReg(ES8316_CLKMGR_DACDIV2, (UInt8)(lrckDiv & 0xFF)))
        return false;

    // 2. Serial Data Port: Codec Master (CBP_CFP), Standard I2S, NB_NF, 16-bit
    //    Matches es8316_set_dai_fmt() + es8316_pcm_hw_params() exactly.
    if (!updateBits(ES8316_SERDATA1, 0xBF, (UInt8)(ES8316_SERDATA1_MASTER | (bclkDiv & 0x1F))))
        return false;
    if (!updateBits(ES8316_SERDATA_ADC, 0x3F, (UInt8)(ES8316_SERDATA2_FMT_I2S | ES8316_SERDATA2_LEN_16)))
        return false;
    if (!updateBits(ES8316_SERDATA_DAC, 0x3F, (UInt8)(ES8316_SERDATA2_FMT_I2S | ES8316_SERDATA2_LEN_16)))
        return false;

    // 3. Analog System Power (preserve chip reset defaults for 0x0E..0x12 just like Linux es8316.c)
    //    ES8316_SYS_PDN: clear bit 0 (DAC Vref), bit 3 (Bias), bit 4 (Analog power)
    if (!updateBits(ES8316_SYS_PDN, 0x19, 0x00))
        return false;

    // 4. DAC Power & Volume (clear Left/Right DAC power-down bits 4,0; preserve active attenuation)
    if (!updateBits(ES8316_DAC_PDN, 0x11, 0x00))
        return false;
    if (!writeReg(ES8316_DAC_VOLL, currentAttenuation))
        return false;
    if (!writeReg(ES8316_DAC_VOLR, currentAttenuation))
        return false;

    // 5. Headphone Mixer (Left DAC Switch = BIT(7), Right DAC Switch = BIT(3), LLIN/RLIN off -> 0x88)
    if (!updateBits(ES8316_HPMIX_SWITCH, 0xCC, 0x88))
        return false;
    if (!updateBits(ES8316_HPMIX_PDN, 0x33, 0x00))
        return false;
    // Mixer gain 0xBB = 0 dB L & R (per es8316.c hpmixer_gain_tlv: 11 = 0 dB)
    if (!writeReg(ES8316_HPMIX_VOL, 0xBB))
        return false;

    // 6. Charge Pump & HPOL/HPOR Output Drivers (preserve chip reset default for CPHP_LDOCTL)
    if (!updateBits(ES8316_CPHP_PDN1, 0x04, 0x00))
        return false;
    if (!updateBits(ES8316_CPHP_PDN2, 0x20, 0x00))
        return false;
    // Clear reserved pdn_Lical/pdn_Rical (bits 7,3) and set HP output gain = 0 dB (bits 5:4, 1:0 = 0)
    if (!updateBits(ES8316_CPHP_ICAL_VOL, 0xBB, 0x00))
        return false;
    // Enable L/R Charge Pump (bits 6,2) and L/R HP Driver (bits 5,1) -> 0x66
    if (!updateBits(ES8316_CPHP_OUTEN, 0x66, 0x66))
        return false;

    return true;
}

bool ES8336Codec::setMute(bool muted)
{
    if (!i2c || !diag.probeOk)
        return false;
    // ES8316_DAC_SET1 bit 5 = soft mute; keep DAC source mux [7:6]=0, polarity [1:0]=0
    bool ok = updateBits(ES8316_DAC_SET1, ES8316_DAC_SET1_MUTE, muted ? ES8316_DAC_SET1_MUTE : 0x00);
    if (ok)
        readReg(ES8316_DAC_SET1, &diag.reg30_dacSet1);
    return ok;
}

bool ES8336Codec::setSoftRampEnabled(bool enabled)
{
    if (!i2c || !diag.probeOk)
        return false;
    // Per Linux es8316.c: SOC_SINGLE("DAC Soft Ramp Switch", ES8316_DAC_SET1, 4, 1, 1)
    // bit 4 is inverted (0 = soft ramp ON, 1 = soft ramp OFF).
    bool ok = updateBits(ES8316_DAC_SET1, ES8316_DAC_SET1_SOFT_RAMP_DISABLE,
                         enabled ? 0x00 : ES8316_DAC_SET1_SOFT_RAMP_DISABLE);
    if (ok)
        readReg(ES8316_DAC_SET1, &diag.reg30_dacSet1);
    return ok;
}

bool ES8336Codec::setHardwareVolume(UInt8 attenuation)
{
    if (attenuation > 0xC0)
        attenuation = 0xC0;
    currentAttenuation = attenuation;
    if (!i2c || !diag.probeOk)
        return false;
    bool okL = writeReg(ES8316_DAC_VOLL, attenuation);
    bool okR = writeReg(ES8316_DAC_VOLR, attenuation);
    if (okL && okR) {
        diag.reg33_dacVolL = attenuation;
        diag.reg34_dacVolR = attenuation;
    }
    return okL && okR;
}

bool ES8336Codec::setOutputPercentVolume(SInt32 percent)
{
    if (percent < 0)
        percent = 0;
    if (percent > 100)
        percent = 100;

    if (percent == 0)
        return setHardwareVolume(0xC0); // -96 dB

    // Pure integer linear-dB mapping matching IOAudioLevelControl (MinDB = -54 dB .. MaxDB = 0 dB).
    // Balanced MacBook-like curve: quiet at 1 tick, clear at 50%, full 0 dB headroom at 100%:
    //   100% -> 0x00 (0.0 dB)   75% -> 0x1B (-13.5 dB)  50% -> 0x36 (-27.0 dB)
    //    25% -> 0x51 (-40.5 dB)  6% -> 0x65 (-50.5 dB)   0% -> 0xC0 (-96.0 dB)
    UInt32 att = ((UInt32)(100 - percent) * 108U) / 100U;
    if (att > 0xC0U)
        att = 0xC0U;
    return setHardwareVolume((UInt8)att);
}

bool ES8336Codec::readHeadphoneJack(bool invertPolarity, bool* outInserted, UInt8* outFlags)
{
    if (!i2c || !diag.probeOk || !outInserted)
        return false;

    UInt8 flags = 0;
    if (!readReg(ES8316_GPIO_FLAG, &flags))
        return false;

    diag.reg4f_gpioFlag = flags;
    if (outFlags)
        *outFlags = flags;

    // Match Linux es8316_irq(): 0x00 means codec is powered down / reset; ignore.
    if (flags == 0x00)
        return false;

    bool inserted = ((flags & ES8316_GPIO_FLAG_HP_NOT_INSERTED) == 0);
    if (invertPolarity)
        inserted = !inserted;

    *outInserted = inserted;
    return true;
}

bool ES8336Codec::setStandby(bool standby)
{
    if (!i2c || !diag.probeOk)
        return false;
    if (standby == inStandby)
        return true;

    if (standby) {
        // Keep VMIDSEL and clocks alive so ES8316_GPIO_FLAG jack detection keeps working.
        setMute(true);
        updateBits(ES8316_CPHP_OUTEN, 0x66, 0x00);
        updateBits(ES8316_DAC_PDN, 0x11, 0x11);
        updateBits(ES8316_HPMIX_PDN, 0x33, 0x33);
        inStandby = true;
    } else {
        // Keep DAC muted while powering analog stages back up and restoring exact attenuation.
        // Wait 60 ms so the charge pump and DC-blocking capacitors fully settle before PA enable.
        setMute(true);
        updateBits(ES8316_HPMIX_PDN, 0x33, 0x00);
        updateBits(ES8316_DAC_PDN, 0x11, 0x00);
        writeReg(ES8316_DAC_VOLL, currentAttenuation);
        writeReg(ES8316_DAC_VOLR, currentAttenuation);
        updateBits(ES8316_CPHP_OUTEN, 0x66, 0x66);
        IOSleep(60);
        inStandby = false;
    }

    refreshDiagnostics();
    return true;
}

void ES8336Codec::powerDown()
{
    if (!i2c || !diag.probeOk)
        return;
    setMute(true);
    writeReg(ES8316_CPHP_OUTEN, 0x00);
    writeReg(ES8316_DAC_PDN, 0x11);
    writeReg(ES8316_HPMIX_PDN, 0x33);
    inStandby = true;
    initialized = false;
}
