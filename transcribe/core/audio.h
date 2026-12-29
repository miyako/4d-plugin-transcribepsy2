// Decoding, channel selection, trimming and resampling to 16 kHz mono Float32.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace transcribe {

constexpr int kSampleRate = 16000;

struct Trim {
    double start_seconds = 0;
    double duration_seconds = 0;  // 0 = to the end
    int channel = 0;              // 0 = mix, otherwise 1-based channel number
};

struct Audio {
    std::vector<float> samples;  // 16 kHz mono
    std::string format;
    int source_sample_rate = 0;
    int source_channels = 0;
    double duration_seconds = 0;  // duration of the selected range
    double decode_ms = 0;
    double preprocess_ms = 0;
};

// Streaming windowed-sinc (Kaiser) sample-rate converter.
class Resampler {
public:
    Resampler(int in_rate, int out_rate);
    void push(const float * in, size_t n, std::vector<float> & out);
    void finish(std::vector<float> & out);

private:
    void drain(std::vector<float> & out, bool final);
    double step_;
    double cutoff_;
    long long half_;
    bool passthrough_;
    std::vector<float> table_;
    std::vector<float> buffer_;
    long long base_ = 0;    // input index of buffer_[0]
    long long total_ = 0;   // input samples received
    long long output_ = 0;  // output samples produced
};

Audio decode_file(const std::string & path, const Trim & trim, const std::atomic<bool> & cancel);
Audio decode_memory(const void * data, size_t size, const Trim & trim, const std::atomic<bool> & cancel);
Audio decode_pcm(const void * data, size_t size, int sample_rate, int channels,
                 const std::string & sample_format, const Trim & trim, const std::atomic<bool> & cancel);

}  // namespace transcribe
