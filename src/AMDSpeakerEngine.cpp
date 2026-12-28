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

bool AMDSpeakerEngine::init(AMDAudioDevice* device, bool hwVolume)
{
    if (!device || !super::init(nullptr))
        return false;
    audioDevice = device;
    useHardwareVolume = hwVolume;
    return true;
}

void AMDSpeakerEngine::free()
{
    if (volCtrl) {
        volCtrl->release();
        volCtrl = nullptr;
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
        if (activeOutput == kOutputHeadphones)
            hpVolume = volume;
        else
            spkVolume = volume;

        activeOutput = targetOutput;
        volume = headphones ? hpVolume : spkVolume;
        fadeInFrame = 0;

        if (volCtrl)
            volCtrl->setValue(volume);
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

    // When hardware DAC volume is active, pass full-scale PCM for best SNR on headphones/speakers.
    // Fallback to quadratic software scaling when -es8336swvol is set.
    float gain = 0.0f;
    if (!muted) {
        if (useHardwareVolume) {
            gain = 1.0f;
        } else if (volume > 0) {
            float norm = (float)volume / (float)SPK_MAX_VOLUME;
            gain = norm * norm;
        }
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

    if (useHardwareVolume)
        audioDevice->setSpeakerHardwareVolume(volume);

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
