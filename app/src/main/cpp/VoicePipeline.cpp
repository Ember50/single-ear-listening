#include "VoicePipeline.h"

#include <algorithm>
#include <cmath>
#include <cstring>

extern "C" {
#include "rnnoise.h"
}

namespace {
constexpr int kMaxDelay = 32;
constexpr float kScale = 1.0f / 32768.0f;
constexpr float kHighPassAlpha = 0.9896f;  // ~80 Hz @ 48 kHz

float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}
}  // namespace

VoicePipeline::VoicePipeline()
        : dry_(kFrameSize, 0.0f),
          wet_(kFrameSize, 0.0f),
          delayLine_(kMaxDelay, 0.0f) {
    denoise_ = rnnoise_create(nullptr);
    if (denoise_ != nullptr && rnnoise_get_frame_size() != kFrameSize) {
        rnnoise_destroy(denoise_);
        denoise_ = nullptr;
    }
}

VoicePipeline::~VoicePipeline() {
    if (denoise_ != nullptr) {
        rnnoise_destroy(denoise_);
        denoise_ = nullptr;
    }
}

void VoicePipeline::configure(const PipelineConfig& config) {
    config_ = config;
    config_.noiseReduction = clampf(config_.noiseReduction, 0.0f, 1.0f);
    config_.beamStrength = clampf(config_.beamStrength, 0.0f, 1.0f);
    config_.gainDb = clampf(config_.gainDb, -6.0f, 18.0f);
    config_.beamDelaySamples = std::clamp(config_.beamDelaySamples, -kMaxDelay + 1, kMaxDelay - 1);
}

void VoicePipeline::applyBeam(const int16_t* input, int channels) {
    const bool stereo = channels >= 2;
    const int rawDelay = config_.beamDelaySamples;
    const int delay = std::abs(rawDelay);
    const bool invertSteer = rawDelay < 0;

    float sumSq = 0.0f;
    int identical = 0;
    int activeFrames = 0;

    for (int n = 0; n < kFrameSize; ++n) {
        float ch0, ch1;
        if (stereo) {
            ch0 = static_cast<float>(input[2 * n]) * kScale;
            ch1 = static_cast<float>(input[2 * n + 1]) * kScale;
            if (config_.swapInputChannels) std::swap(ch0, ch1);

            const int l = static_cast<int>(input[2 * n]);
            const int r = static_cast<int>(input[2 * n + 1]);
            if (std::abs(l - r) <= 1) ++identical;
            activeFrames = n + 1;
            sumSq += ch0 * ch0 + ch1 * ch1;
        } else {
            ch0 = ch1 = static_cast<float>(input[n]) * kScale;
            sumSq += ch0 * ch0;
        }

        float target = config_.deafSideLeft ? ch0 : ch1;
        float other = config_.deafSideLeft ? ch1 : ch0;
        if (invertSteer) std::swap(target, other);

        delayLine_[delayPos_] = other;
        const int readPos = (delayPos_ - delay + kMaxDelay) % kMaxDelay;
        const float delayed = delayLine_[readPos];
        delayPos_ = (delayPos_ + 1) % kMaxDelay;

        float mono = target;
        if (stereo && config_.beamStrength > 0.01f && delay > 0) {
            // 一阶端射差分波束：增强患侧方向、抑制另一侧；低频由高通补偿
            const float differential = target - 0.95f * delayed;
            const float s = config_.beamStrength;
            mono = ((1.0f - s) * target + s * differential) / (1.0f + 0.35f * s);
        }
        dry_[n] = mono;
    }

    const float rms = std::sqrt(sumSq / static_cast<float>(kFrameSize * (stereo ? 2 : 1)));
    stats_.inputRms = 0.92f * stats_.inputRms + 0.08f * rms;
    stats_.inputChannels = stereo ? 2 : 1;
    if (stereo && rms > 0.0005f && activeFrames == kFrameSize) {
        const float ratio = static_cast<float>(identical) / static_cast<float>(activeFrames);
        stats_.identicalRatio = 0.95f * stats_.identicalRatio + 0.05f * ratio;
    }
}

void VoicePipeline::runHighPass(float* data, int frames) {
    for (int n = 0; n < frames; ++n) {
        const float x = data[n];
        const float y = kHighPassAlpha * (hpPrevY_ + x - hpPrevX_);
        hpPrevX_ = x;
        hpPrevY_ = y;
        data[n] = y;
    }
}

void VoicePipeline::updateAgc(float rms) {
    const float desired = clampf(0.14f / std::max(rms, 0.006f), 0.55f, 4.0f);
    agcGain_ += 0.08f * (desired - agcGain_);
}

void VoicePipeline::processFrame(const int16_t* input, int inputChannels,
                                 int16_t* stereoOutput) {
    if (input == nullptr || stereoOutput == nullptr) return;
    inputChannels = (inputChannels >= 2) ? 2 : 1;

    applyBeam(input, inputChannels);
    runHighPass(dry_.data(), kFrameSize);

    float speechProb = 0.0f;
    if (denoise_ != nullptr) {
        speechProb = rnnoise_process_frame(denoise_, wet_.data(), dry_.data());
    } else {
        wet_ = dry_;
    }
    stats_.speechProb = 0.85f * stats_.speechProb + 0.15f * speechProb;

    const float nr = config_.noiseReduction;
    const float gateTarget = (!config_.vadGate || speechProb > 0.25f) ? 1.0f : 0.18f;
    gateEnv_ += 0.06f * (gateTarget - gateEnv_);

    float sumSq = 0.0f;
    for (int n = 0; n < kFrameSize; ++n) {
        float v = (1.0f - nr) * dry_[n] + nr * wet_[n];
        v *= gateEnv_;
        dry_[n] = v;
        sumSq += v * v;
    }
    updateAgc(std::sqrt(sumSq / static_cast<float>(kFrameSize)));

    const float linearGain = agcGain_ * std::pow(10.0f, config_.gainDb / 20.0f);
    const float norm = 1.0f / std::tanh(1.2f);
    float outSumSq = 0.0f;

    for (int n = 0; n < kFrameSize; ++n) {
        const float v = clampf(std::tanh(dry_[n] * linearGain * 1.2f) * norm, -1.0f, 1.0f);
        outSumSq += v * v;

        const float left = (!config_.outputToHealthyEarOnly || !config_.deafSideLeft) ? v : 0.0f;
        const float right = (!config_.outputToHealthyEarOnly || config_.deafSideLeft) ? v : 0.0f;
        stereoOutput[2 * n] = static_cast<int16_t>(clampf(left, -1.0f, 1.0f) * 32767.0f);
        stereoOutput[2 * n + 1] = static_cast<int16_t>(clampf(right, -1.0f, 1.0f) * 32767.0f);
    }

    const float outRms = std::sqrt(outSumSq / static_cast<float>(kFrameSize));
    stats_.outputRms = 0.92f * stats_.outputRms + 0.08f * outRms;
    ++stats_.framesProcessed;
}
