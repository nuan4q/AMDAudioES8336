//
//  AMDMicEngine.cpp
//  AMDAudioES8336
//

#include "AMDMicEngine.hpp"
#include "AMDAudioDevice.hpp"
#include "AMDAudioRegs.hpp"

#include <IOKit/audio/IOAudioDefines.h>
#include <IOKit/audio/IOAudioLevelControl.h>
#include <IOKit/audio/IOAudioToggleControl.h>

#define super IOAudioEngine

OSDefineMetaClassAndStructors(AMDMicEngine, IOAudioEngine);

bool AMDMicEngine::init(AMDAudioDevice* device)
{
    if (!device || !super::init(nullptr))
        return false;
    audioDevice = device;
    return true;
}

void AMDMicEngine::free()
{
    super::free();
}

bool AMDMicEngine::createControls()
{
    IOAudioLevelControl* volCtrl = IOAudioLevelControl::createVolumeControl(
        volume,
        0,
        MIC_MAX_VOLUME,
        -(22 << 16) + 32768,
        0,
        kIOAudioControlChannelIDAll,
        kIOAudioControlChannelNameAll,
        0,
        kIOAudioControlUsageInput
    );
    if (!volCtrl)
        return false;

    volCtrl->setValueChangeHandler((IOAudioControl::IntValueChangeHandler)gainChangeHandler, this);
    addDefaultAudioControl(volCtrl);
    volCtrl->release();

    IOAudioToggleControl* muteCtrl = IOAudioToggleControl::createMuteControl(
        false,
        kIOAudioControlChannelIDAll,
        kIOAudioControlChannelNameAll,
        0,
        kIOAudioControlUsageInput
    );
    if (muteCtrl) {
        muteCtrl->setValueChangeHandler((IOAudioControl::IntValueChangeHandler)muteChangeHandler, this);
        addDefaultAudioControl(muteCtrl);
        muteCtrl->release();
    }

    return true;
}

IOAudioStream* AMDMicEngine::createNewAudioStream(void* sampleBuffer, UInt32 sampleBufferSize)
{
    IOAudioStream* stream = new IOAudioStream;
    if (!stream)
        return nullptr;

    if (!stream->initWithAudioEngine(this, kIOAudioStreamDirectionInput, 1)) {
        stream->release();
        return nullptr;
    }

    IOAudioSampleRate rate = { MIC_SAMPLE_RATE, 0 };
    IOAudioStreamFormat format = {
        MIC_NUM_CHANNELS,
        kIOAudioStreamSampleFormatLinearPCM,
        kIOAudioStreamNumericRepresentationSignedInt,
        MIC_SAMPLE_DEPTH,
        MIC_SAMPLE_WIDTH,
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

IOReturn AMDMicEngine::gainChangeHandler(IOService* target, IOAudioControl* control,
                                         SInt32 oldValue, SInt32 newValue)
{
    AMDMicEngine* that = OSDynamicCast(AMDMicEngine, target);
    if (!that)
        return kIOReturnBadArgument;
    that->volume = newValue;
    return kIOReturnSuccess;
}

IOReturn AMDMicEngine::muteChangeHandler(IOService* target, IOAudioControl* control,
                                         SInt32 oldValue, SInt32 newValue)
{
    AMDMicEngine* that = OSDynamicCast(AMDMicEngine, target);
    if (!that)
        return kIOReturnBadArgument;
    that->muted = (newValue != 0);
    return kIOReturnSuccess;
}

bool AMDMicEngine::initHardware(IOService* provider)
{
    if (!super::initHardware(provider))
        return false;

    setDescription("AMD Digital Microphone (Ryzen 5500U)");
    setProperty("AMDAudioEngineRole", "PDMInput");
    setProperty("ContinuityBaselineBeforeDMA", true);
    setProperty("ContinuityWrapCrossingTimestamp", true);

    IOAudioSampleRate initialRate = { MIC_SAMPLE_RATE, 0 };
    setSampleRate(&initialRate);
    setNumSampleFramesPerBuffer(MIC_NUM_FRAMES);
    setInputSampleOffset(2 * MIC_PERIOD_FRAMES);

    if (!createControls())
        return false;

    IOAudioStream* stream = createNewAudioStream(
        audioDevice->getMicDMABuffer(), MIC_BUFFER_SIZE
    );
    if (!stream)
        return false;

    addAudioStream(stream);
    stream->release();
    return true;
}

void AMDMicEngine::stop(IOService* provider)
{
    super::stop(provider);
}

IOReturn AMDMicEngine::convertInputSamples(
    const void* sampleBuf, void* destBuf,
    UInt32 firstSampleFrame, UInt32 numSampleFrames,
    const IOAudioStreamFormat* streamFormat, IOAudioStream* audioStream)
{
    float* floatDestBuf = (float*)destBuf;
    const SInt32* inputBuf32 = &(((const SInt32*)sampleBuf)[firstSampleFrame * streamFormat->fNumChannels]);

    const float volScale = muted ? 0.0f : (((float)volume / (float)MIC_MAX_VOLUME) * MIC_SOFTWARE_GAIN);

    while (numSampleFrames-- > 0) {
        float sample;
        if (streamFormat->fNumChannels == 2) {
            // Ryzen 5500U profile: right PDM slot carries the active DMIC capsule cleanly
            sample = (float)inputBuf32[1] / (float)INT32_MAX;
            inputBuf32 += 2;
        } else {
            sample = (float)(*inputBuf32++) / (float)INT32_MAX;
        }

        float highPassed = sample - highPassPrevInput + MIC_HIGHPASS_COEFF * highPassPrevOutput;
        highPassPrevInput = sample;
        highPassPrevOutput = highPassed;
        sample = highPassed * volScale;

        float mag = sample >= 0.0f ? sample : -sample;
        if (mag > 1.0f)
            inputOverloadFrameCount++;

        if (mag > MIC_SOFT_LIMITER_KNEE) {
            float excess = mag - MIC_SOFT_LIMITER_KNEE;
            mag = MIC_SOFT_LIMITER_KNEE + excess / (1.0f + MIC_SOFT_LIMITER_STRENGTH * excess);
            sample = sample >= 0.0f ? mag : -mag;
        }

        if (startupFadeFrame < MIC_STARTUP_FADE_FRAMES) {
            sample *= (float)startupFadeFrame / (float)MIC_STARTUP_FADE_FRAMES;
            startupFadeFrame++;
        }

        for (UInt32 ch = 0; ch < streamFormat->fNumChannels; ch++)
            *floatDestBuf++ = sample;

        convertedFrameCount++;
    }

    return kIOReturnSuccess;
}

UInt32 AMDMicEngine::getCurrentSampleFrame()
{
    return (UInt32)(audioDevice->getMicRelativeByteCount() % MIC_BUFFER_SIZE) / MIC_FRAME_SIZE;
}

IOReturn AMDMicEngine::performAudioEngineStart()
{
    takeTimeStamp(false);
    startupFadeFrame = 0;
    highPassPrevInput = 0.0f;
    highPassPrevOutput = 0.0f;
    convertedFrameCount = 0;
    inputOverloadFrameCount = 0;

    IOReturn ret = audioDevice->startMicDMA(MIC_BUFFER_SIZE, MIC_PERIOD_SIZE);
    if (ret != kIOReturnSuccess)
        return ret;

    return kIOReturnSuccess;
}

IOReturn AMDMicEngine::performAudioEngineStop()
{
    IOReturn ret = audioDevice->stopMicDMA();
    setProperty("MicConvertedFrames", convertedFrameCount, 64);
    setProperty("MicOverloadFrames", inputOverloadFrameCount, 64);
    return ret;
}

IOReturn AMDMicEngine::performFormatChange(
    IOAudioStream* audioStream, const IOAudioStreamFormat* newFormat,
    const IOAudioSampleRate* newSampleRate)
{
    if (newSampleRate && newSampleRate->whole != MIC_SAMPLE_RATE)
        return kIOReturnUnsupported;
    return kIOReturnSuccess;
}
