#include "audio.h"
#include "common.h"

#if defined(_WIN32) && !defined(NOMINMAX)
#define NOMINMAX  // miniaudio includes windows.h
#endif
#define MA_NO_DEVICE_IO
#define MA_NO_ENGINE
#define MA_NO_NODE_GRAPH
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_ENCODING
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace transcribe {
namespace {

constexpr int kZeroCrossings = 32;
constexpr int kTableResolution = 512;  // table points per zero crossing

double bessel0(double x) {
    double sum = 1, term = 1;
    for (int k = 1; k < 40; ++k) {
        term *= (x / (2 * k)) * (x / (2 * k));
        sum += term;
    }
    return sum;
}

double elapsed_ms(std::chrono::steady_clock::time_point since) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - since).count();
}

// Selects the range and channel from interleaved source frames and resamples.
class Collector {
public:
    Collector(int rate, int channels, const Trim & trim, const std::string & format)
        : channels_(channels), resampler_(rate, kSampleRate), channel_(trim.channel) {
        if (rate < 1000 || rate > 768000) throw Error(kUnsupportedAudio, "Unsupported sample rate");
        if (channels < 1 || channels > 254) throw Error(kUnsupportedAudio, "Unsupported channel count");
        if (channel_ > channels) throw Error(kInvalidOption, "Option \"channel\" exceeds the number of channels");
        audio_.format = format;
        audio_.source_sample_rate = rate;
        audio_.source_channels = channels;
        skip_ = static_cast<long long>(std::llround(trim.start_seconds * rate));
        remaining_ = trim.duration_seconds > 0
            ? std::max<long long>(1, std::llround(trim.duration_seconds * rate)) : -1;
    }

    // Returns false once the requested range is complete.
    bool add(const float * frames, size_t count) {
        const size_t skipped = static_cast<size_t>(std::min<long long>(skip_, static_cast<long long>(count)));
        skip_ -= static_cast<long long>(skipped);
        size_t take = count - skipped;
        if (remaining_ >= 0) take = static_cast<size_t>(std::min<long long>(remaining_, static_cast<long long>(take)));
        mono_.resize(take);
        const float * src = frames + skipped * channels_;
        for (size_t i = 0; i < take; ++i, src += channels_) {
            float v = 0;
            if (channel_ > 0) v = src[channel_ - 1];
            else {
                for (int c = 0; c < channels_; ++c) v += src[c];
                v /= static_cast<float>(channels_);
            }
            mono_[i] = std::isfinite(v) ? std::max(-8.0f, std::min(8.0f, v)) : 0.0f;
        }
        const auto started = std::chrono::steady_clock::now();
        resampler_.push(mono_.data(), take, audio_.samples);
        audio_.preprocess_ms += elapsed_ms(started);
        frames_ += static_cast<long long>(take);
        // 4 hours of 16 kHz audio is about 920 MB of samples.
        if (audio_.samples.size() > size_t{4} * 3600 * kSampleRate)
            throw Error(kOutOfMemory, "Recordings longer than 4 hours must be split");
        if (remaining_ >= 0) remaining_ -= static_cast<long long>(take);
        return remaining_ != 0;
    }

    Audio finish() {
        if (frames_ == 0) {
            if (skip_ > 0) throw Error(kInvalidOption, "Option \"startSeconds\" is beyond the end of the recording");
            throw Error(kAudioDecodeFailed, "The audio contains no samples");
        }
        resampler_.finish(audio_.samples);
        audio_.duration_seconds = static_cast<double>(frames_) / audio_.source_sample_rate;
        return std::move(audio_);
    }

private:
    int channels_;
    Resampler resampler_;
    int channel_;
    long long skip_ = 0, remaining_ = -1, frames_ = 0;
    std::vector<float> mono_;
    Audio audio_;
};

std::string sniff(const unsigned char * p, size_t n) {
    if (n >= 12 && (!std::memcmp(p, "RIFF", 4) || !std::memcmp(p, "RF64", 4)) && !std::memcmp(p + 8, "WAVE", 4)) return "wav";
    if (n >= 4 && !std::memcmp(p, "fLaC", 4)) return "flac";
    if (n >= 3 && !std::memcmp(p, "ID3", 3)) return "mp3";
    // MPEG audio layer III frame sync.
    if (n >= 2 && p[0] == 0xFF && (p[1] & 0xE0) == 0xE0 && (p[1] & 0x06) == 0x02) return "mp3";
    throw Error(kUnsupportedAudio, "Unsupported audio format (WAV, FLAC and MP3 are supported)");
}

ma_decoder_config decoder_config(const std::string & format) {
    ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 0, 0);
    config.encodingFormat = format == "wav" ? ma_encoding_format_wav
        : format == "flac" ? ma_encoding_format_flac : ma_encoding_format_mp3;
    return config;
}

Audio drain(ma_decoder & decoder, const std::string & format, const Trim & trim,
            const std::atomic<bool> & cancel) {
    struct Guard {
        ma_decoder * d;
        ~Guard() { ma_decoder_uninit(d); }
    } guard{&decoder};
    const auto started = std::chrono::steady_clock::now();
    ma_format sample_format;
    ma_uint32 channels = 0, rate = 0;
    if (ma_decoder_get_data_format(&decoder, &sample_format, &channels, &rate, nullptr, 0) != MA_SUCCESS)
        throw Error(kAudioDecodeFailed, "Cannot read the audio format");
    Collector collector(static_cast<int>(rate), static_cast<int>(channels), trim, format);
    std::vector<float> chunk(4096 * static_cast<size_t>(channels));
    for (;;) {
        if (cancel.load()) throw Error(kCancelled, "Transcription cancelled");
        ma_uint64 read = 0;
        const ma_result result = ma_decoder_read_pcm_frames(&decoder, chunk.data(), 4096, &read);
        if (read > 0 && !collector.add(chunk.data(), static_cast<size_t>(read))) break;
        if (result == MA_AT_END || (result == MA_SUCCESS && read == 0)) break;
        if (result != MA_SUCCESS) throw Error(kAudioDecodeFailed, "The audio is corrupt or truncated");
    }
    Audio audio = collector.finish();
    audio.decode_ms = std::max(0.0, elapsed_ms(started) - audio.preprocess_ms);
    return audio;
}

}  // namespace

Resampler::Resampler(int in_rate, int out_rate)
    : step_(static_cast<double>(in_rate) / out_rate),
      cutoff_(0.945 * std::min(1.0, static_cast<double>(out_rate) / std::max(1, in_rate))),
      passthrough_(in_rate == out_rate) {
    half_ = static_cast<long long>(std::ceil(kZeroCrossings / cutoff_));
    if (passthrough_) return;
    const double beta = 8.6, pi = 3.14159265358979323846;
    table_.resize(kZeroCrossings * kTableResolution + 2, 0.0f);
    for (size_t i = 0; i <= static_cast<size_t>(kZeroCrossings) * kTableResolution; ++i) {
        const double x = static_cast<double>(i) / kTableResolution;
        const double sinc = i == 0 ? 1.0 : std::sin(pi * x) / (pi * x);
        const double r = x / kZeroCrossings;
        table_[i] = static_cast<float>(sinc * bessel0(beta * std::sqrt(std::max(0.0, 1 - r * r))) / bessel0(beta));
    }
}

void Resampler::push(const float * in, size_t n, std::vector<float> & out) {
    total_ += static_cast<long long>(n);
    if (passthrough_) {
        out.insert(out.end(), in, in + n);
        return;
    }
    buffer_.insert(buffer_.end(), in, in + n);
    drain(out, false);
}

void Resampler::finish(std::vector<float> & out) {
    if (!passthrough_) drain(out, true);
}

void Resampler::drain(std::vector<float> & out, bool final) {
    for (;;) {
        const double t = output_ * step_;
        const long long center = static_cast<long long>(t);
        if (final ? t >= static_cast<double>(total_) : center + half_ >= total_) break;
        const long long first = std::max<long long>(0, center - half_ + 1);
        const long long last = std::min(total_ - 1, center + half_);
        double sum = 0;
        for (long long i = first; i <= last; ++i) {
            const double pos = std::fabs(t - static_cast<double>(i)) * cutoff_ * kTableResolution;
            const size_t k = static_cast<size_t>(pos);
            if (k >= static_cast<size_t>(kZeroCrossings) * kTableResolution) continue;
            const double frac = pos - static_cast<double>(k);
            sum += buffer_[static_cast<size_t>(i - base_)] * (table_[k] + frac * (table_[k + 1] - table_[k]));
        }
        out.push_back(static_cast<float>(sum * cutoff_));
        ++output_;
    }
    const long long keep = std::max<long long>(0, static_cast<long long>(output_ * step_) - half_);
    if (keep - base_ > 65536) {
        buffer_.erase(buffer_.begin(), buffer_.begin() + static_cast<std::ptrdiff_t>(keep - base_));
        base_ = keep;
    }
}

Audio decode_file(const std::string & path, const Trim & trim, const std::atomic<bool> & cancel) {
    unsigned char head[12] = {};
    size_t got = 0;
#ifdef _WIN32
    const int length = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    std::wstring wide(length > 0 ? length : 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &wide[0], length);
    FILE * file = _wfopen(wide.c_str(), L"rb");
#else
    FILE * file = std::fopen(path.c_str(), "rb");
#endif
    if (!file) throw Error(kAudioDecodeFailed, "Cannot open the audio file");
    got = std::fread(head, 1, sizeof(head), file);
    std::fclose(file);
    const std::string format = sniff(head, got);
    const ma_decoder_config config = decoder_config(format);
    ma_decoder decoder;
#ifdef _WIN32
    const ma_result result = ma_decoder_init_file_w(wide.c_str(), &config, &decoder);
#else
    const ma_result result = ma_decoder_init_file(path.c_str(), &config, &decoder);
#endif
    if (result != MA_SUCCESS) throw Error(kAudioDecodeFailed, "Cannot decode the audio file");
    return drain(decoder, format, trim, cancel);
}

Audio decode_memory(const void * data, size_t size, const Trim & trim, const std::atomic<bool> & cancel) {
    if (!data || size == 0) throw Error(kAudioDecodeFailed, "The audio BLOB is empty");
    const std::string format = sniff(static_cast<const unsigned char *>(data), size);
    const ma_decoder_config config = decoder_config(format);
    ma_decoder decoder;
    if (ma_decoder_init_memory(data, size, &config, &decoder) != MA_SUCCESS)
        throw Error(kAudioDecodeFailed, "Cannot decode the audio BLOB");
    return drain(decoder, format, trim, cancel);
}

Audio decode_pcm(const void * data, size_t size, int sample_rate, int channels,
                 const std::string & sample_format, const Trim & trim, const std::atomic<bool> & cancel) {
    if (sample_format != "f32" && sample_format != "s16")
        throw Error(kInvalidOption, "Option \"sampleFormat\" must be \"f32\" or \"s16\"");
    Collector collector(sample_rate, channels, trim, sample_format);
    const size_t width = sample_format == "f32" ? 4 : 2;
    const size_t frame = width * static_cast<size_t>(channels);
    if (!data || size == 0 || size % frame != 0)
        throw Error(kInvalidOption, "The PCM BLOB length is not a whole number of frames");
    const unsigned char * bytes = static_cast<const unsigned char *>(data);
    std::vector<float> chunk;
    for (size_t done = 0, frames = size / frame; done < frames;) {
        if (cancel.load()) throw Error(kCancelled, "Transcription cancelled");
        const size_t n = std::min<size_t>(4096, frames - done);
        chunk.resize(n * channels);
        for (size_t i = 0; i < chunk.size(); ++i) {
            const unsigned char * p = bytes + (done * channels + i) * width;
            if (width == 4) std::memcpy(&chunk[i], p, 4);  // supported targets are little-endian
            else {
                int16_t v;
                std::memcpy(&v, p, 2);
                chunk[i] = static_cast<float>(v) / 32768.0f;
            }
        }
        if (!collector.add(chunk.data(), n)) break;
        done += n;
    }
    return collector.finish();
}

}  // namespace transcribe
