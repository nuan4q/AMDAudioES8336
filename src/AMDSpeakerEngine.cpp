//
//  AMDSpeakerEngine.cpp
//  AMDAudioES8336
//

#include "AMDSpeakerEngine.hpp"
#include "AMDAudioDevice.hpp"
#include "AMDAudioRegs.hpp"

#include <IOKit/audio/IOAudioDefines.h>
#include <IOKit/audio/IOAudioLevelControl.h>
#include <IOKit/audio/IOAudioSelectorControl.h>
#include <IOKit/audio/IOAudioToggleControl.h>

#define super IOAudioEngine

OSDefineMetaClassAndStructors(AMDSpeakerEngine, IOAudioEngine);

bool AMDSpeakerEngine::init(AMDAudioDevice* device, bool hwVolume, bool enableDSP, UInt32 boostDb)
{
    if (!device || !super::init(nullptr))
        return false;
    audioDevice = device;
    useHardwareVolume = hwVolume;
    dspEnabled = enableDSP;
    speakerBoostDb = (boostDb <= 12) ? boostDb : 12;
    return true;
}

void AMDSpeakerEngine::free()
{
    if (volCtrl) {
        volCtrl->release();
        volCtrl = nullptr;
    }
    if (muteCtrl) {
        muteCtrl->release();
        muteCtrl = nullptr;
    }
    if (outputSelector) {
        outputSelector->release();
        outputSelector = nullptr;
    }
    super::free();
}

bool AMDSpeakerEngine::createControls()
{
    volCtrl = IOAudioLevelControl::createVolumeControl(
        volume,
        0,
        SPK_MAX_VOLUME,
        -(54 << 16),
        0,
        kIOAudioControlChannelIDAll,
        kIOAudioControlChannelNameAll,
        0,
        kIOAudioControlUsageOutput
    );
    if (!volCtrl)
        return false;

    volCtrl->setValueChangeHandler((IOAudioControl::IntValueChangeHandler)volumeChangeHandler, this);
    addDefaultAudioControl(volCtrl);

    muteCtrl = IOAudioToggleControl::createMuteControl(
        false,
        kIOAudioControlChannelIDAll,
        kIOAudioControlChannelNameAll,
        0,
        kIOAudioControlUsageOutput
    );
    if (!muteCtrl)
        return false;

    muteCtrl->setValueChangeHandler((IOAudioControl::IntValueChangeHandler)muteChangeHandler, this);
    addDefaultAudioControl(muteCtrl);

    outputSelector = IOAudioSelectorControl::createOutputSelector(
        activeOutput,
        kIOAudioControlChannelIDAll,
        kIOAudioControlChannelNameAll,
        0
    );
    if (outputSelector) {
        outputSelector->addAvailableSelection(kOutputSpeakers, "Internal Speakers");
        outputSelector->addAvailableSelection(kOutputHeadphones, "Headphones");
        outputSelector->setValueChangeHandler(
            (IOAudioControl::IntValueChangeHandler)outputChangeHandler, this
        );
        addDefaultAudioControl(outputSelector);
    }

    return true;
}

IOAudioStream* AMDSpeakerEngine::createNewAudioStream(void* sampleBuffer, UInt32 sampleBufferSize)
{
    IOAudioStream* stream = new IOAudioStream;
    if (!stream)
        return nullptr;

    if (!stream->initWithAudioEngine(this, kIOAudioStreamDirectionOutput, 1)) {
        stream->release();
        return nullptr;
    }

    stream->setTerminalType(OUTPUT_SPEAKER);

    IOAudioSampleRate rate = { SPK_SAMPLE_RATE, 0 };
    IOAudioStreamFormat format = {
        SPK_NUM_CHANNELS,
        kIOAudioStreamSampleFormatLinearPCM,
        kIOAudioStreamNumericRepresentationSignedInt,
        SPK_SAMPLE_DEPTH,
        SPK_SAMPLE_WIDTH,
        kIOAudioStreamAlignmentLowByte,
        kIOAudioStreamByteOrderLittleEndian,
        true,
        0
    };

    stream->setSampleBuffer(sampleBuffer, sampleBufferSize);
    stream->addAvailableFormat(&format, &rate, &rate);
    stream->setFormat(&format);
    return stream;
}

IOReturn AMDSpeakerEngine::volumeChangeHandler(IOService* target, IOAudioControl* control,
                                               SInt32 oldValue, SInt32 newValue)
{
    AMDSpeakerEngine* that = OSDynamicCast(AMDSpeakerEngine, target);
    if (!that)
        return kIOReturnBadArgument;
    that->volume = newValue;
    if (that->activeOutput == kOutputHeadphones)
        that->hpVolume = newValue;
    else
        that->spkVolume = newValue;
    if (that->useHardwareVolume && that->audioDevice)
        that->audioDevice->setSpeakerHardwareVolume(newValue);
    return kIOReturnSuccess;
}

IOReturn AMDSpeakerEngine::muteChangeHandler(IOService* target, IOAudioControl* control,
                                             SInt32 oldValue, SInt32 newValue)
{
    AMDSpeakerEngine* that = OSDynamicCast(AMDSpeakerEngine, target);
    if (!that)
        return kIOReturnBadArgument;
    that->muted = (newValue != 0);
    if (that->activeOutput == kOutputHeadphones)
        that->hpMuted = that->muted;
    else
        that->spkMuted = that->muted;
    if (that->audioDevice)
        that->audioDevice->setSpeakerHardwareMute(that->muted);
    return kIOReturnSuccess;
}

IOReturn AMDSpeakerEngine::outputChangeHandler(IOService* target, IOAudioControl* control,
                                               SInt32 oldValue, SInt32 newValue)
{
    AMDSpeakerEngine* that = OSDynamicCast(AMDSpeakerEngine, target);
    if (!that)
        return kIOReturnBadArgument;
    if (newValue != kOutputSpeakers && newValue != kOutputHeadphones)
        return kIOReturnBadArgument;
    that->setActiveOutput(newValue == kOutputHeadphones, false);
    return kIOReturnSuccess;
}

void AMDSpeakerEngine::setActiveOutput(bool headphones, bool updateSelector)
{
    SInt32 targetOutput = headphones ? kOutputHeadphones : kOutputSpeakers;
    if (targetOutput != activeOutput) {
        if (activeOutput == kOutputHeadphones) {
            hpVolume = volume;
            hpMuted = muted;
        } else {
            spkVolume = volume;
            spkMuted = muted;
        }

        activeOutput = targetOutput;
        volume = headphones ? hpVolume : spkVolume;
        muted = headphones ? hpMuted : spkMuted;
        fadeInFrame = 0;
        hpfPrevInL = 0.0f;
        hpfPrevOutL = 0.0f;
        hpfPrevInR = 0.0f;
        hpfPrevOutR = 0.0f;

        if (volCtrl)
            volCtrl->setValue(volume);
        if (muteCtrl)
            muteCtrl->setValue(muted ? 1 : 0);
        if (updateSelector && outputSelector)
            outputSelector->setValue(activeOutput);
    }

    if (audioDevice) {
        audioDevice->setSpeakerOutputRoute(headphones, muted);
        if (useHardwareVolume)
            audioDevice->setSpeakerHardwareVolume(volume);
    }
}

bool AMDSpeakerEngine::initHardware(IOService* provider)
{
    if (!super::initHardware(provider))
        return false;

    setDescription("AMD Built-in Speakers (ES8336)");
    setProperty("AMDAudioEngineRole", "I2SOutput");

    IOAudioSampleRate initialRate = { SPK_SAMPLE_RATE, 0 };
    setSampleRate(&initialRate);
    setNumSampleFramesPerBuffer(SPK_NUM_FRAMES);
    setOutputSampleOffset(SPK_PERIOD_FRAMES);

    if (!createControls())
        return false;

    IOAudioStream* stream = createNewAudioStream(
        audioDevice->getSpeakerDMABuffer(), SPK_BUFFER_SIZE
    );
    if (!stream)
        return false;

    addAudioStream(stream);
    stream->release();
    return true;
}

void AMDSpeakerEngine::stop(IOService* provider)
{
    super::stop(provider);
}

IOReturn AMDSpeakerEngine::clipOutputSamples(
    const void* mixBuf, void* sampleBuf,
    UInt32 firstSampleFrame, UInt32 numSampleFrames,
    const IOAudioStreamFormat* streamFormat, IOAudioStream* audioStream)
{
    const UInt32 channels = streamFormat->fNumChannels;
    const UInt32 startIndex = firstSampleFrame * channels;
    const float* inBuf = &(((const float*)mixBuf)[startIndex]);
    SInt16* outBuf = &(((SInt16*)sampleBuf)[startIndex]);

    // Lookup table for 0..12 dB linear gain (no libm powf() in kernel).
    static const float kDbGainTable[13] = {
        1.000f, 1.122f, 1.259f, 1.413f, 1.585f, 1.778f,
        1.995f, 2.239f, 2.512f, 2.818f, 3.162f, 3.548f, 3.981f
    };

    const bool applySpeakerDSP = dspEnabled && (activeOutput == kOutputSpeakers);

    // When hardware DAC volume is active, pass full-scale PCM for best SNR on headphones.
    // On Internal Speakers, apply ADAPTIVE loudness boost (0 dB below 40%, ramping smoothly
    // to speakerBoostDb at 100%) + HPF + soft limiter so low volume stays quiet while mid-range
    // steps feel natural and responsive like a real MacBook!
    float gain = 0.0f;
    if (!muted) {
        if (useHardwareVolume) {
            gain = 1.0f;
        } else if (volume > 0) {
            float norm = (float)volume / (float)SPK_MAX_VOLUME;
            gain = norm * norm;
        }
        if (applySpeakerDSP && volume > 40) {
            float maxBoost = kDbGainTable[speakerBoostDb <= 12 ? speakerBoostDb : 12];
            float t = (float)(volume - 40) / 60.0f; // 0.0 at 40% -> 1.0 at 100%
            gain *= 1.0f + t * (maxBoost - 1.0f);
        }
    }

    for (UInt32 frame = 0; frame < numSampleFrames; frame++) {
        float frameGain = gain;
        if (fadeInFrame < SPK_FADE_IN_FRAMES) {
            frameGain *= (float)fadeInFrame / (float)SPK_FADE_IN_FRAMES;
            fadeInFrame++;
        }

        for (UInt32 ch = 0; ch < channels; ch++) {
            float raw = *inBuf++;
            float s = raw;

            if (applySpeakerDSP && channels == 2) {
                if (ch == 0) {
                    float hp = raw - hpfPrevInL + SPK_HPF_COEFF * hpfPrevOutL;
                    hpfPrevInL = raw;
                    hpfPrevOutL = hp;
                    s = hp;
                } else {
                    float hp = raw - hpfPrevInR + SPK_HPF_COEFF * hpfPrevOutR;
                    hpfPrevInR = raw;
                    hpfPrevOutR = hp;
                    s = hp;
                }
            }

            s *= frameGain;

            if (applySpeakerDSP) {
                float mag = (s >= 0.0f) ? s : -s;
                if (mag > SPK_LIMITER_KNEE) {
                    float excess = mag - SPK_LIMITER_KNEE;
                    mag = SPK_LIMITER_KNEE + excess / (1.0f + SPK_LIMITER_STRENGTH * excess);
                    s = (s >= 0.0f) ? mag : -mag;
                }
            }

            if (s > 1.0f)
                s = 1.0f;
            else if (s < -1.0f)
                s = -1.0f;
            *outBuf++ = (SInt16)(s * 32767.0f);
        }
        clippedFrameCount++;
    }

    return kIOReturnSuccess;
}

UInt32 AMDSpeakerEngine::getCurrentSampleFrame()
{
    return (UInt32)(audioDevice->getSpeakerRelativeByteCount() % SPK_BUFFER_SIZE) / SPK_FRAME_SIZE;
}

IOReturn AMDSpeakerEngine::performAudioEngineStart()
{
    fadeInFrame = 0;
    hpfPrevInL = 0.0f;
    hpfPrevOutL = 0.0f;
    hpfPrevInR = 0.0f;
    hpfPrevOutR = 0.0f;
    clippedFrameCount = 0;

    if (useHardwareVolume)
        audioDevice->setSpeakerHardwareVolume(volume);

    IOReturn ret = audioDevice->startSpeakerDMA(SPK_BUFFER_SIZE, SPK_PERIOD_SIZE, muted);
    if (ret != kIOReturnSuccess)
        return ret;

    // Take initial timestamp AFTER standby exit / anti-pop settling and DMA start
    // so CoreAudio's clock aligns precisely with the live I2S ring position.
    takeTimeStamp(false);
    return kIOReturnSuccess;
}

IOReturn AMDSpeakerEngine::performAudioEngineStop()
{
    IOReturn ret = audioDevice->stopSpeakerDMA();
    setProperty("SpkClippedFrames", clippedFrameCount, 64);
    return ret;
}

IOReturn AMDSpeakerEngine::performFormatChange(
    IOAudioStream* audioStream, const IOAudioStreamFormat* newFormat,
    const IOAudioSampleRate* newSampleRate)
{
    if (newSampleRate && newSampleRate->whole != SPK_SAMPLE_RATE)
        return kIOReturnUnsupported;
    return kIOReturnSuccess;
}
