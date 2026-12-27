#ifndef SINGLEEAR_AUDIO_ENGINE_H
#define SINGLEEAR_AUDIO_ENGINE_H

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include <oboe/Oboe.h>

#include "RingBuffer.h"
#include "VoicePipeline.h"

class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();

    bool start(int preferredInputChannels);
    void stop();
    void configure(const PipelineConfig& config);
    std::vector<float> stats() const;
    std::string status() const { return status_; }

private:
    class InputCallback : public oboe::AudioStreamCallback {
    public:
        explicit InputCallback(AudioEngine* owner) : owner_(owner) {}
        oboe::DataCallbackResult onAudioReady(oboe::AudioStream* stream,
                                              void* audioData,
                                              int32_t numFrames) override;
        void onErrorBeforeClose(oboe::AudioStream* stream, oboe::Result error) override;
        void onErrorAfterClose(oboe::AudioStream* stream, oboe::Result error) override;
    private:
        AudioEngine* owner_;
    };

    class OutputCallback : public oboe::AudioStreamCallback {
    public:
        explicit OutputCallback(AudioEngine* owner) : owner_(owner) {}
        oboe::DataCallbackResult onAudioReady(oboe::AudioStream* stream,
                                              void* audioData,
                                              int32_t numFrames) override;
        void onErrorBeforeClose(oboe::AudioStream* stream, oboe::Result error) override;
        void onErrorAfterClose(oboe::AudioStream* stream, oboe::Result error) override;
    private:
        AudioEngine* owner_;
    };

    bool openInputStream(int preferredChannels);
    void processAvailableBlocks();

    VoicePipeline pipeline_;
    InputCallback inputCallback_;
    OutputCallback outputCallback_;
    std::shared_ptr<oboe::AudioStream> inputStream_;
    std::shared_ptr<oboe::AudioStream> outputStream_;

    // 采集端交错 PCM16（1 或 2 声道），回放端固定立体声 PCM16
    RingBuffer<int16_t> captureRing_{480 * 2 * 8};
    RingBuffer<int16_t> playbackRing_{480 * 2 * 8};
    std::vector<int16_t> captureFrame_;
    std::vector<int16_t> processedFrame_;
    std::vector<int16_t> outputScratch_;

    std::atomic<int> captureChannels_{1};
    std::atomic<int> inputUnderruns_{0};
    std::atomic<int> outputUnderruns_{0};
    std::atomic<bool> running_{false};
    std::string status_;
};

#endif  // SINGLEEAR_AUDIO_ENGINE_H
