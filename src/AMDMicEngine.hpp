//
//  AMDMicEngine.hpp
//  AMDAudioES8336
//
//  PDM / DMIC input engine for AMD ACP3x (Ryzen 5 5500U profile).
//

#ifndef AMDMicEngine_hpp
#define AMDMicEngine_hpp

#include <IOKit/audio/IOAudioEngine.h>

class AMDAudioDevice;

class AMDMicEngine : public IOAudioEngine {
    OSDeclareDefaultStructors(AMDMicEngine);

    static constexpr UInt32 MIC_SAMPLE_RATE    = 48000;
    static constexpr UInt32 MIC_NUM_CHANNELS   = 2;
    static constexpr UInt32 MIC_SAMPLE_DEPTH   = 32;
    static constexpr UInt32 MIC_SAMPLE_WIDTH   = 32;
    static constexpr UInt32 MIC_FRAME_SIZE     = MIC_NUM_CHANNELS * (MIC_SAMPLE_WIDTH / 8); // 8 bytes
    static constexpr UInt32 MIC_BUFFER_SIZE    = 32768; // 8 x 4KB pages = 4096 frames
    static constexpr UInt32 MIC_PERIOD_SIZE    = 8192;  // 2 x 4KB pages = 1024 frames
    static constexpr UInt32 MIC_NUM_FRAMES     = MIC_BUFFER_SIZE / MIC_FRAME_SIZE;
    static constexpr UInt32 MIC_PERIOD_FRAMES  = MIC_PERIOD_SIZE / MIC_FRAME_SIZE;
    static constexpr SInt32 MIC_MAX_VOLUME     = 100;
    static constexpr SInt32 MIC_DEFAULT_VOLUME = 50;

    static constexpr float MIC_SOFTWARE_GAIN        = 2.0f;
    static constexpr float MIC_HIGHPASS_COEFF       = 0.996f;
    static constexpr float MIC_SOFT_LIMITER_KNEE    = 0.85f;
    static constexpr float MIC_SOFT_LIMITER_STRENGTH = 6.0f;
    static constexpr UInt32 MIC_STARTUP_FADE_FRAMES = 4096;

    AMDAudioDevice* audioDevice = nullptr;
    SInt32 volume = MIC_DEFAULT_VOLUME;
    bool muted = false;

    float highPassPrevInput = 0.0f;
    float highPassPrevOutput = 0.0f;
    UInt32 startupFadeFrame = 0;
    UInt64 convertedFrameCount = 0;
    UInt64 inputOverloadFrameCount = 0;

    bool createControls();
    IOAudioStream* createNewAudioStream(void* sampleBuffer, UInt32 sampleBufferSize);

    static IOReturn gainChangeHandler(IOService* target, IOAudioControl* control,
                                      SInt32 oldValue, SInt32 newValue);
    static IOReturn muteChangeHandler(IOService* target, IOAudioControl* control,
                                      SInt32 oldValue, SInt32 newValue);

public:
    static constexpr UInt32 kBufferSize = MIC_BUFFER_SIZE;
    static constexpr UInt32 kPeriodSize = MIC_PERIOD_SIZE;

    bool init(AMDAudioDevice* device);
    void free() override;

    bool initHardware(IOService* provider) override;
    void stop(IOService* provider) override;

    IOReturn convertInputSamples(const void* sampleBuf, void* destBuf,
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

#endif /* AMDMicEngine_hpp */
