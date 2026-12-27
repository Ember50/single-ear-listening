#include "AudioEngine.h"

#include <android/log.h>
#include <cstring>

#define LOG_TAG "SingleEarEngine"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace {
constexpr int32_t kSampleRate = 48000;
constexpr int kOutputChannels = 2;

}  // namespace

AudioEngine::AudioEngine()
        : inputCallback_(this),
          outputCallback_(this),
          captureFrame_(VoicePipeline::kFrameSize * 2, 0),
          processedFrame_(VoicePipeline::kFrameSize * 2, 0),
          outputScratch_(2048, 0) {}

AudioEngine::~AudioEngine() { stop(); }

bool AudioEngine::openInputStream(int preferredChannels) {
    struct Candidate {
        int channels;
        oboe::InputPreset preset;
        const char* label;
    };
    Candidate candidates[] = {
            {preferredChannels >= 2 ? 2 : 1, oboe::InputPreset::Unprocessed, "Unprocessed"},
            {1, oboe::InputPreset::Unprocessed, "Unprocessed-mono"},
            {1, oboe::InputPreset::VoiceRecognition, "VoiceRecognition-mono"},
    };

    for (const auto& c : candidates) {
        oboe::AudioStreamBuilder builder;
        builder.setDirection(oboe::Direction::Input)
                ->setSharingMode(oboe::SharingMode::Exclusive)
                ->setPerformanceMode(oboe::PerformanceMode::LowLatency)
                ->setFormat(oboe::AudioFormat::I16)
                ->setSampleRate(kSampleRate)
                ->setChannelCount(c.channels)
                ->setInputPreset(c.preset)
                ->setCallback(&inputCallback_);

        oboe::Result result = builder.openStream(inputStream_);
        if (result == oboe::Result::OK && inputStream_ != nullptr) {
            captureChannels_.store(inputStream_->getChannelCount());
            status_ = std::string("input: ") + c.label + ", ch=" +
                      std::to_string(inputStream_->getChannelCount()) +
                      ", rate=" + std::to_string(inputStream_->getSampleRate());
            LOGI("%s", status_.c_str());
            return true;
        }
        LOGI("Input candidate %s ch=%d failed: %s", c.label, c.channels,
             oboe::convertToText(result));
    }
    status_ = "failed to open input stream";
    LOGE("%s", status_.c_str());
    return false;
}

bool AudioEngine::start(int preferredInputChannels) {
    if (running_.load()) return true;
    captureRing_.clear();
    playbackRing_.clear();
    inputUnderruns_.store(0);
    outputUnderruns_.store(0);

    if (!openInputStream(preferredInputChannels)) return false;

    oboe::AudioStreamBuilder outBuilder;
    outBuilder.setDirection(oboe::Direction::Output)
            ->setSharingMode(oboe::SharingMode::Shared)
            ->setPerformanceMode(oboe::PerformanceMode::LowLatency)
            ->setFormat(oboe::AudioFormat::I16)
            ->setSampleRate(kSampleRate)
            ->setChannelCount(kOutputChannels)
            ->setUsage(oboe::Usage::Media)
            ->setContentType(oboe::ContentType::Speech)
            ->setCallback(&outputCallback_);

    oboe::Result result = outBuilder.openStream(outputStream_);
    if (result != oboe::Result::OK || outputStream_ == nullptr) {
        LOGE("Output stream failed: %s", oboe::convertToText(result));
        status_ = "failed to open output stream";
        inputStream_->requestStop();
        inputStream_->close();
        inputStream_.reset();
        return false;
    }

    status_ += " | output: ch=" + std::to_string(outputStream_->getChannelCount()) +
               ", rate=" + std::to_string(outputStream_->getSampleRate());

    result = inputStream_->requestStart();
    if (result != oboe::Result::OK) {
        LOGE("Input start failed: %s", oboe::convertToText(result));
        stop();
        return false;
    }
    result = outputStream_->requestStart();
    if (result != oboe::Result::OK) {
        LOGE("Output start failed: %s", oboe::convertToText(result));
        stop();
        return false;
    }
    running_.store(true);
    LOGI("Engine started: %s", status_.c_str());
    return true;
}

void AudioEngine::stop() {
    running_.store(false);
    if (inputStream_ != nullptr) {
        inputStream_->requestStop();
        inputStream_->close();
        inputStream_.reset();
    }
    if (outputStream_ != nullptr) {
        outputStream_->requestStop();
        outputStream_->close();
        outputStream_.reset();
    }
    captureRing_.clear();
    playbackRing_.clear();
}

void AudioEngine::configure(const PipelineConfig& config) {
    pipeline_.configure(config);
}

std::vector<float> AudioEngine::stats() const {
    const PipelineStats s = pipeline_.stats();
    return {s.inputRms, s.outputRms, s.speechProb, s.identicalRatio,
            static_cast<float>(s.inputChannels), static_cast<float>(s.framesProcessed),
            static_cast<float>(inputUnderruns_.load()), static_cast<float>(outputUnderruns_.load())};
}

void AudioEngine::processAvailableBlocks() {
    const int channels = captureChannels_.load();
    const size_t blockSamples = static_cast<size_t>(VoicePipeline::kFrameSize) * channels;
    for (int i = 0; i < 4; ++i) {
        if (captureRing_.available() < blockSamples) break;
        const size_t got = captureRing_.read(captureFrame_.data(), blockSamples);
        if (got < blockSamples) break;
        pipeline_.processFrame(captureFrame_.data(), channels, processedFrame_.data());
        playbackRing_.write(processedFrame_.data(), VoicePipeline::kFrameSize * 2);
    }
}

oboe::DataCallbackResult AudioEngine::InputCallback::onAudioReady(
        oboe::AudioStream* stream, void* audioData, int32_t numFrames) {
    const int channels = owner_->captureChannels_.load();
    const size_t written = owner_->captureRing_.write(
            static_cast<const int16_t*>(audioData),
            static_cast<size_t>(numFrames) * channels);
    if (written < static_cast<size_t>(numFrames) * channels) {
        ++owner_->inputUnderruns_;
    }
    (void)stream;
    return oboe::DataCallbackResult::Continue;
}

void AudioEngine::InputCallback::onErrorBeforeClose(oboe::AudioStream*, oboe::Result error) {
    LOGE("Input callback error: %s", oboe::convertToText(error));
}

void AudioEngine::InputCallback::onErrorAfterClose(oboe::AudioStream*, oboe::Result error) {
    LOGE("Input stream closed with error: %s", oboe::convertToText(error));
    owner_->running_.store(false);
}

oboe::DataCallbackResult AudioEngine::OutputCallback::onAudioReady(
        oboe::AudioStream* stream, void* audioData, int32_t numFrames) {
    owner_->processAvailableBlocks();
    auto* out = static_cast<int16_t*>(audioData);
    const int outChannels = stream->getChannelCount();
    const size_t stereoNeeded = static_cast<size_t>(numFrames) * 2;
    if (owner_->outputScratch_.size() < stereoNeeded) {
        owner_->outputScratch_.resize(stereoNeeded);
    }
    int16_t* src = owner_->outputScratch_.data();
    const size_t got = owner_->playbackRing_.read(src, stereoNeeded);
    if (got < stereoNeeded) {
        std::memset(src + got, 0, (stereoNeeded - got) * sizeof(int16_t));
        ++owner_->outputUnderruns_;
    }
    if (outChannels == 2) {
        std::memcpy(out, src, stereoNeeded * sizeof(int16_t));
    } else {
        // HFP 通话模式可能强制单声道输出：取健听耳所在声道
        const int healthyChannel = owner_->pipeline_.config().deafSideLeft ? 1 : 0;
        for (int32_t n = 0; n < numFrames; ++n) {
            out[n] = src[2 * n + healthyChannel];
        }
    }
    return oboe::DataCallbackResult::Continue;
}

void AudioEngine::OutputCallback::onErrorBeforeClose(oboe::AudioStream*, oboe::Result error) {
    LOGE("Output callback error: %s", oboe::convertToText(error));
}

void AudioEngine::OutputCallback::onErrorAfterClose(oboe::AudioStream*, oboe::Result error) {
    LOGE("Output stream closed with error: %s", oboe::convertToText(error));
    owner_->running_.store(false);
}
