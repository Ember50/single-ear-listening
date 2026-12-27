#ifndef SINGLEEAR_VOICE_PIPELINE_H
#define SINGLEEAR_VOICE_PIPELINE_H

#include <cstdint>
#include <vector>

struct PipelineConfig {
    int sampleRate = 48000;
    bool deafSideLeft = true;
    bool swapInputChannels = false;   // 校准左右麦物理顺序
    bool outputToHealthyEarOnly = true;
    float noiseReduction = 0.85f;     // 0..1, RNNoise 干湿混合
    float beamStrength = 0.70f;       // 0..1, 双麦定向波束强度
    int beamDelaySamples = 6;         // 阵元间距/声速对应的延迟采样数
    float gainDb = 6.0f;              // -6..18 dB
    bool vadGate = true;
};

struct PipelineStats {
    float inputRms = 0.0f;
    float outputRms = 0.0f;
    float speechProb = 0.0f;
    float identicalRatio = 0.0f;      // 双声道逐样本同源比例（检测伪立体声）
    int inputChannels = 1;
    int framesProcessed = 0;
};

class VoicePipeline {
public:
    static constexpr int kFrameSize = 480;  // 48 kHz * 10 ms, RNNoise 帧长

    VoicePipeline();
    ~VoicePipeline();

    VoicePipeline(const VoicePipeline&) = delete;
    VoicePipeline& operator=(const VoicePipeline&) = delete;

    void configure(const PipelineConfig& config);
    PipelineConfig config() const { return config_; }
    PipelineStats stats() const { return stats_; }

    // 输入交错 PCM16（1 或 2 声道），输出交错 PCM16 立体声（每个声道 kFrameSize 帧）
    void processFrame(const int16_t* input, int inputChannels,
                      int16_t* stereoOutput);

private:
    void applyBeam(const int16_t* input, int channels);
    void runHighPass(float* data, int frames);
    void updateAgc(float rms);

    PipelineConfig config_;
    PipelineStats stats_;
    struct DenoiseState* denoise_ = nullptr;
    std::vector<float> dry_;          // 波束+高通后的干声
    std::vector<float> wet_;          // RNNoise 输出
    std::vector<float> delayLine_;    // 波束成形延迟线
    float hpPrevX_ = 0.0f;
    float hpPrevY_ = 0.0f;
    float agcGain_ = 1.0f;
    float gateEnv_ = 1.0f;
    int delayPos_ = 0;
};

#endif  // SINGLEEAR_VOICE_PIPELINE_H
