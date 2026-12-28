//
//  AMDSpeakerEngine.cpp
//  AMDAudioES8336
//

#include "AMDSpeakerEngine.hpp"
#include "AMDAudioDevice.hpp"
#include "AMDAudioRegs.hpp"

#include <IOKit/audio/IOAudioDefines.h>
#include <IOKit/audio/IOAudioLevelControl.h>
#include <IOKit/audio/IOAudioToggleControl.h>

#define super IOAudioEngine

OSDefineMetaClassAndStructors(AMDSpeakerEngine, IOAudioEngine);

bool AMDSpeakerEngine::init(AMDAudioDevice* device)
{
    if (!device || !super::init(nullptr))
        return false;
    audioDevice = device;
    return true;
}

void AMDSpeakerEngine::free()
{
    super::free();
}

bool AMDSpeakerEngine::createControls()
{
    IOAudioLevelControl* volCtrl = IOAudioLevelControl::createVolumeControl(
        volume,
        0,
        SPK_MAX_VOLUME,
        -(48 << 16),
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
    volCtrl->release();

    IOAudioToggleControl* muteCtrl = IOAudioToggleControl::createMuteControl(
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
    muteCtrl->release();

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
    return kIOReturnSuccess;
}

IOReturn AMDSpeakerEngine::muteChangeHandler(IOService* target, IOAudioControl* control,
                                             SInt32 oldValue, SInt32 newValue)
{
    AMDSpeakerEngine* that = OSDynamicCast(AMDSpeakerEngine, target);
    if (!that)
        return kIOReturnBadArgument;
    that->muted = (newValue != 0);
    if (that->audioDevice)
        that->audioDevice->setSpeakerHardwareMute(that->muted);
    return kIOReturnSuccess;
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

    // Quadratic perceptual volume curve (smooth low-end control on laptop speakers)
    float gain = 0.0f;
    if (!muted && volume > 0) {
        float norm = (float)volume / (float)SPK_MAX_VOLUME;
        gain = norm * norm;
    }

    for (UInt32 frame = 0; frame < numSampleFrames; frame++) {
        float frameGain = gain;
        if (fadeInFrame < SPK_FADE_IN_FRAMES) {
            frameGain *= (float)fadeInFrame / (float)SPK_FADE_IN_FRAMES;
            fadeInFrame++;
        }

        for (UInt32 ch = 0; ch < channels; ch++) {
            float s = (*inBuf++) * frameGain;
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
    takeTimeStamp(false);
    fadeInFrame = 0;
    clippedFrameCount = 0;

    IOReturn ret = audioDevice->startSpeakerDMA(SPK_BUFFER_SIZE, SPK_PERIOD_SIZE, muted);
    if (ret != kIOReturnSuccess)
        return ret;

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
