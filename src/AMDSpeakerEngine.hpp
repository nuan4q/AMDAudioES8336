//
//  AMDSpeakerEngine.hpp
//  AMDAudioES8336
//
//  I2S_SP TX playback engine for AMD ACP3x -> Everest ES8336 internal speakers.
//

#ifndef AMDSpeakerEngine_hpp
#define AMDSpeakerEngine_hpp

#include <IOKit/audio/IOAudioEngine.h>

class AMDAudioDevice;
class IOAudioLevelControl;
class IOAudioToggleControl;
class IOAudioSelectorControl;

class AMDSpeakerEngine : public IOAudioEngine {
    OSDeclareDefaultStructors(AMDSpeakerEngine);

    static constexpr UInt32 SPK_SAMPLE_RATE        = 48000;
    static constexpr UInt32 SPK_NUM_CHANNELS       = 2;
    static constexpr UInt32 SPK_SAMPLE_DEPTH       = 16;
    static constexpr UInt32 SPK_SAMPLE_WIDTH       = 16;
    static constexpr UInt32 SPK_FRAME_SIZE         = SPK_NUM_CHANNELS * (SPK_SAMPLE_WIDTH / 8); // 4 bytes
    static constexpr UInt32 SPK_BUFFER_SIZE        = 32768; // 8 x 4KB pages = 8192 frames (~170 ms)
    static constexpr UInt32 SPK_PERIOD_SIZE        = 4096;  // 1 x 4KB page  = 1024 frames (~21.3 ms)
    static constexpr UInt32 SPK_NUM_FRAMES         = SPK_BUFFER_SIZE / SPK_FRAME_SIZE;
    static constexpr UInt32 SPK_PERIOD_FRAMES      = SPK_PERIOD_SIZE / SPK_FRAME_SIZE;
    static constexpr SInt32 SPK_MAX_VOLUME         = 100;
    static constexpr SInt32 SPK_DEFAULT_VOLUME     = 60;
    static constexpr SInt32 HP_DEFAULT_VOLUME      = 35;
    static constexpr UInt32 SPK_FADE_IN_FRAMES     = 960; // 20 ms smooth ramp @ 48 kHz

    static constexpr SInt32 kOutputSpeakers        = 0;
    static constexpr SInt32 kOutputHeadphones      = 1;

    // 1st-order High-Pass (~100 Hz @ 48 kHz) & soft limiter for small MateBook speakers
    static constexpr float SPK_HPF_COEFF           = 0.987f;
    static constexpr float SPK_LIMITER_KNEE        = 0.80f;
    static constexpr float SPK_LIMITER_STRENGTH    = 2.0f;

    AMDAudioDevice* audioDevice = nullptr;
    IOAudioLevelControl* volCtrl = nullptr;
    IOAudioToggleControl* muteCtrl = nullptr;
    IOAudioSelectorControl* outputSelector = nullptr;

    SInt32 volume = SPK_DEFAULT_VOLUME;
    SInt32 spkVolume = SPK_DEFAULT_VOLUME;
    SInt32 hpVolume = HP_DEFAULT_VOLUME;
    SInt32 activeOutput = kOutputSpeakers;
    bool useHardwareVolume = true;
    bool dspEnabled = true;
    UInt32 speakerBoostDb = 6; // +6 dB default loudness boost for Internal Speakers only
    bool muted = false;
    bool spkMuted = false;
    bool hpMuted = false;
    float hpfPrevInL = 0.0f;
    float hpfPrevOutL = 0.0f;
    float hpfPrevInR = 0.0f;
    float hpfPrevOutR = 0.0f;
    UInt32 fadeInFrame = 0;
    UInt64 clippedFrameCount = 0;

    bool createControls();
    IOAudioStream* createNewAudioStream(void* sampleBuffer, UInt32 sampleBufferSize);

    static IOReturn volumeChangeHandler(IOService* target, IOAudioControl* control,
                                        SInt32 oldValue, SInt32 newValue);
    static IOReturn muteChangeHandler(IOService* target, IOAudioControl* control,
                                      SInt32 oldValue, SInt32 newValue);
    static IOReturn outputChangeHandler(IOService* target, IOAudioControl* control,
                                        SInt32 oldValue, SInt32 newValue);

public:
    static constexpr UInt32 kBufferSize = SPK_BUFFER_SIZE;
    static constexpr UInt32 kPeriodSize = SPK_PERIOD_SIZE;

    bool init(AMDAudioDevice* device, bool hwVolume, bool enableDSP, UInt32 boostDb);
    void free() override;

    void setActiveOutput(bool headphones, bool updateSelector);
    SInt32 getActiveVolume() const { return volume; }
    bool isHeadphonesActive() const { return activeOutput == kOutputHeadphones; }
    bool isMuted() const { return muted; }

    bool initHardware(IOService* provider) override;
    void stop(IOService* provider) override;

    IOReturn clipOutputSamples(const void* mixBuf, void* sampleBuf,
                               UInt32 firstSampleFrame, UInt32 numSampleFrames,
                               const IOAudioStreamFormat* streamFormat,
                               IOAudioStream* audioStream) override;

    UInt32 getCurrentSampleFrame() override;
    IOReturn performAudioEngineStart() override;
    IOReturn performAudioEngineStop() override;
    IOReturn performFormatChange(IOAudioStream* audioStream,
                                 const IOAudioStreamFormat* newFormat,
                                 const IOAudioSampleRate* newSampleRate) override;
};

#endif /* AMDSpeakerEngine_hpp */
