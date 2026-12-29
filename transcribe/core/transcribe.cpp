#include "transcribe.h"
#include "audio.h"
#include "common.h"

#include <parakeet/engine.h>
#include <parakeet/fit.h>
#include <parakeet/log.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <deque>
#include <map>
#include <memory>
#include <new>
#include <set>
#include <thread>

#if defined(_M_X64)
#include <intrin.h>
#endif

#ifndef TRANSCRIBE_VERSION
#define TRANSCRIBE_VERSION "0.0.0"
#endif
#ifndef TRANSCRIBE_ENGINE_COMMIT
#define TRANSCRIBE_ENGINE_COMMIT "unknown"
#endif
#ifndef TRANSCRIBE_GGML_COMMIT
#define TRANSCRIBE_GGML_COMMIT "unknown"
#endif

namespace transcribe {
namespace {

// Leaked on purpose: engine and ggml threads may log during process teardown.
struct Log {
    std::mutex mutex;
    std::deque<Json> entries;
};
Log & the_log() {
    static Log * log = new Log;
    return *log;
}

void engine_log(ggml_log_level level, const char * text, void *) {
    if (!text || level == GGML_LOG_LEVEL_DEBUG) return;
    try {
        std::string line(text);
        while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
        if (line.size() > 2000) line.resize(2000);
        if (line.empty() || line.find_first_not_of('.') == std::string::npos) return;
        log_message(level == GGML_LOG_LEVEL_ERROR ? "error" : level == GGML_LOG_LEVEL_WARN ? "warning" : "info", line);
    } catch (...) {
    }
}

void install_log() {
    static std::once_flag once;
    std::call_once(once, [] { parakeet_log_set(engine_log, nullptr); });
}

struct Slot {
    int handle = 0;
    std::string path;
    int threads = 0;
    std::unique_ptr<parakeet::Engine> engine;
    std::mutex inference;           // one inference per engine
    std::set<Control *> operations; // guarded by the registry mutex
    bool unloading = false;         // guarded by the registry mutex
};

std::mutex registry_mutex;
std::mutex load_mutex;  // ggml backend initialisation is not audited for concurrency
std::map<int, std::shared_ptr<Slot>> & registry() {
    static auto * slots = new std::map<int, std::shared_ptr<Slot>>;
    return *slots;
}
int next_handle = 1;

std::shared_ptr<Slot> find_slot(int handle) {
    std::lock_guard<std::mutex> lock(registry_mutex);
    auto it = registry().find(handle);
    return it == registry().end() ? nullptr : it->second;
}

// Keeps the slot alive and visible to abort/unload for the duration of one operation.
class Operation {
public:
    Operation(int handle, Control & control) : control_(control) {
        std::lock_guard<std::mutex> lock(registry_mutex);
        auto it = registry().find(handle);
        if (it == registry().end()) throw Error(kInvalidHandle, "Unknown or unloaded model handle");
        if (it->second->unloading) throw Error(kBusy, "The model is being unloaded");
        slot = it->second;
        slot->operations.insert(&control_);
    }
    ~Operation() {
        std::lock_guard<std::mutex> lock(registry_mutex);
        slot->operations.erase(&control_);
    }
    std::shared_ptr<Slot> slot;

private:
    Control & control_;
};

bool cpu_supported() {
#if defined(_M_X64)
    int info[4];
    __cpuid(info, 1);
    const bool fma = info[2] & (1 << 12), osxsave = info[2] & (1 << 27), avx = info[2] & (1 << 28),
               f16c = info[2] & (1 << 29);
    __cpuidex(info, 7, 0);
    const bool avx2 = info[1] & (1 << 5), bmi2 = info[1] & (1 << 8);
    return fma && osxsave && avx && f16c && avx2 && bmi2 && (_xgetbv(0) & 6) == 6;
#elif defined(__x86_64__)
    return __builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma") && __builtin_cpu_supports("bmi2");
#else
    return true;
#endif
}

void require_cpu() {
    if (!cpu_supported())
        throw Error(kModelLoadFailed, "This computer's processor lacks AVX2, FMA, F16C and BMI2, which the plugin requires");
}

struct Backend {
    std::string name = "auto";
    int gpu_layers = 0;
};

Backend backend_option(const Options & o) {
    Backend b;
    b.name = o.text("backend", "auto");
    const bool gpu = o.boolean("gpu", true);
    if (b.name != "auto" && b.name != "cpu" && b.name != "metal")
        throw Error(kInvalidOption, "Option \"backend\" must be \"auto\", \"cpu\" or \"metal\"");
#if !(defined(__APPLE__) && defined(__aarch64__))
    if (b.name == "metal") throw Error(kInvalidOption, "The Metal backend is only available on Apple Silicon");
    b.name = "cpu";
#else
    if (b.name == "auto" && !gpu) b.name = "cpu";
    if (b.name == "metal" && !gpu) throw Error(kInvalidOption, "Option \"gpu\" is false but \"backend\" is \"metal\"");
    b.gpu_layers = b.name == "cpu" ? 0 : 99;
#endif
    return b;
}

// Encoder frames are 80 ms apart for these FastConformer models.
void long_form_options(const Options & o, int & window_frames, int & context_frames) {
    const double window = o.number("longFormWindowSeconds", 0, 0, 600);
    const double overlap = o.number("longFormOverlap", 0, 0, 0.9);
    window_frames = static_cast<int>(window / 0.08 + 0.5);
    context_frames = static_cast<int>(window_frames * overlap / 2 + 0.5);
}

std::string join_segments(const std::vector<parakeet::StreamingSegment> & segments) {
    std::string text;
    for (const auto & s : segments) {
        if (!text.empty() && s.starts_word && !s.text.empty() && s.text.front() != ' ') text += ' ';
        text += s.text;
    }
    return text;
}

std::string trimmed(const std::string & s) {
    const size_t first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    return s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1);
}

Trim trim_options(const Options & o) {
    Trim t;
    t.start_seconds = o.number("startSeconds", 0, 0, 86400);
    t.duration_seconds = o.number("durationSeconds", 0, 0, 86400);
    const Json * channel = o.get("channel");
    if (channel && !(channel->type == Json::String && channel->s == "mix")) {
        if (channel->type != Json::Number || channel->n < 1 || channel->n > 254 || channel->n != std::floor(channel->n))
            throw Error(kInvalidOption, "Option \"channel\" must be \"mix\" or a channel number starting at 1");
        t.channel = static_cast<int>(channel->n);
    }
    return t;
}

using Decoder = std::function<Audio(const Options &, const Trim &, const std::atomic<bool> &)>;

std::string run(int handle, const std::string & options_text, Control & control, const Decoder & decode) {
    try {
        const auto started = std::chrono::steady_clock::now();
        Operation operation(handle, control);
        const Options o(options_text);
        const Trim trim = trim_options(o);
        const bool want_segments = o.boolean("segments", false);
        const double segment_seconds = o.number("segmentSeconds", 1.0, 0.1, 60);

        control.set("decode", 0, 0);
        Audio audio = decode(o, trim, control.cancel);
        const double total = audio.duration_seconds;
        // Very short input is padded so the encoder has at least half a second.
        if (audio.samples.size() < kSampleRate / 2) audio.samples.resize(kSampleRate / 2, 0.0f);

        control.set("preprocess", 0, total);
        std::unique_lock<std::mutex> inference(operation.slot->inference);
        if (control.cancel.load()) throw Error(kCancelled, "Transcription cancelled");
        control.set("transcribe", 0, total);
        log_message("info", "Transcribing " + Json(total).dump() + " s with model " + std::to_string(handle));

        parakeet::Engine & engine = *operation.slot->engine;
        const int n = static_cast<int>(audio.samples.size());
        parakeet::EngineResult result;
        std::vector<parakeet::StreamingSegment> segments;
        if (want_segments) {
            parakeet::StreamingOptions stream;
            stream.sample_rate = kSampleRate;
            stream.chunk_ms = static_cast<int>(segment_seconds * 1000);
            result = engine.transcribe_samples_stream(
                audio.samples.data(), n, kSampleRate, stream,
                [&](const parakeet::StreamingSegment & s) {
                    segments.push_back(s);
                    control.set("transcribe", std::min(total, s.end_s), total);
                });
        } else {
            result = engine.transcribe_samples(audio.samples.data(), n, kSampleRate);
        }
        inference.unlock();
        // A cancelled engine call returns normally with partial text.
        if (control.cancel.load()) throw Error(kCancelled, "Transcription cancelled");
        control.set("transcribe", total, total);

        Json out = Json::object();
        out["success"] = true;
        out["cancelled"] = false;
        out["text"] = trimmed(want_segments && result.text.empty() ? join_segments(segments) : result.text);
        Json list = Json::array();
        for (const auto & s : segments) {
            const std::string text = trimmed(s.text);
            if (text.empty()) continue;
            Json item = Json::object();
            item["text"] = text;
            item["start"] = trim.start_seconds + s.start_s;
            item["end"] = trim.start_seconds + std::min(total, s.end_s);
            item["startsWord"] = s.starts_word;
            list.push(item);
        }
        out["segments"] = list;
        out["audio"]["format"] = audio.format;
        out["audio"]["sourceSampleRate"] = audio.source_sample_rate;
        out["audio"]["sourceChannels"] = audio.source_channels;
        out["audio"]["durationSeconds"] = total;
        const double total_ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        out["timing"]["audioDecodeMs"] = audio.decode_ms;
        out["timing"]["preprocessMs"] = audio.preprocess_ms + result.preprocess_ms;
        out["timing"]["encoderMs"] = result.encoder_ms;
        out["timing"]["decoderMs"] = result.decode_ms;
        out["timing"]["totalMs"] = total_ms;
        out["timing"]["realTimeFactor"] = total > 0 ? total_ms / 1000.0 / total : 0.0;
        out["backend"] = engine.backend_name();
        out["encoderFrames"] = result.encoder_frames;
        log_message("info", "Transcription finished in " + Json(total_ms).dump() + " ms");
        return out.dump();
    } catch (const Error & e) {
        log_message(e.code == kCancelled ? "info" : "error", e.what());
        return failure(e.code, e.what());
    } catch (const std::bad_alloc &) {
        log_message("error", "Out of memory");
        return failure(kOutOfMemory, "Insufficient memory");
    } catch (const std::exception & e) {
        if (control.cancel.load()) return failure(kCancelled, "Transcription cancelled");
        log_message("error", e.what());
        return failure(kEngineError, e.what());
    } catch (...) {
        log_message("error", "Unknown engine error");
        return failure(kEngineError, "Unknown engine error");
    }
}

}  // namespace

void log_message(const std::string & level, const std::string & message) {
    Json entry = Json::object();
    entry["time"] = static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
    entry["level"] = level;
    entry["message"] = message;
    Log & log = the_log();
    std::lock_guard<std::mutex> lock(log.mutex);
    log.entries.push_back(std::move(entry));
    if (log.entries.size() > 1000) log.entries.pop_front();
}

Json log_entries() {
    Log & log = the_log();
    std::lock_guard<std::mutex> lock(log.mutex);
    Json list = Json::array();
    for (const auto & e : log.entries) list.push(e);
    return list;
}

std::string log_json() { return log_entries().dump(); }

std::string Control::progress(int model) const {
    std::lock_guard<std::mutex> lock(mutex_);
    Json out = Json::object();
    out["model"] = model;
    out["phase"] = phase_;
    out["processedSeconds"] = processed_;
    out["totalSeconds"] = total_;
    return out.dump();
}

std::string failure(int code, const std::string & message) {
    Json out = Json::object();
    out["success"] = false;
    out["cancelled"] = code == kCancelled;
    out["error"]["code"] = code;
    out["error"]["message"] = message;
    return out.dump();
}

int load_model(const std::string & path, const std::string & options_text) {
    try {
        install_log();
        const Options o(options_text);
        const Backend backend = backend_option(o);
        parakeet::EngineOptions e;
        e.model_gguf_path = path;
        e.n_threads = static_cast<int>(o.integer("threads", 0, 0, 512));
        e.verbose = o.boolean("verbose", false);
        e.prewarm = o.boolean("prewarm", false);
        e.prewarm_audio_seconds = static_cast<float>(o.number("prewarmSeconds", 1.0, 0.1, 60));
        e.backend = backend.name;
        e.n_gpu_layers = backend.gpu_layers;
        long_form_options(o, e.long_form_window_frames, e.long_form_context_frames);
        require_cpu();

        auto slot = std::make_shared<Slot>();
        slot->path = path;
        slot->threads = e.n_threads;
        {
            std::lock_guard<std::mutex> lock(load_mutex);
            log_message("info", "Loading model " + path);
            slot->engine = std::make_unique<parakeet::Engine>(e);
        }
        if (!slot->engine->is_transcription_model())
            throw Error(kModelLoadFailed, "The file is not a transcription model");
        std::lock_guard<std::mutex> lock(registry_mutex);
        slot->handle = next_handle++;
        registry()[slot->handle] = slot;
        log_message("info", "Model " + std::to_string(slot->handle) + " loaded on " + slot->engine->backend_name());
        return slot->handle;
    } catch (const std::exception & e) {
        log_message("error", std::string("Model load failed: ") + e.what());
    } catch (...) {
        log_message("error", "Model load failed");
    }
    return 0;
}

void unload_model(int handle, const std::function<void()> & yield) {
    std::shared_ptr<Slot> slot = find_slot(handle);
    if (!slot) {
        log_message("warning", "Unload: unknown model handle " + std::to_string(handle));
        return;
    }
    {
        std::lock_guard<std::mutex> lock(registry_mutex);
        slot->unloading = true;
    }
    for (;;) {
        {
            std::lock_guard<std::mutex> lock(registry_mutex);
            if (slot->operations.empty()) {
                registry().erase(handle);
                break;
            }
            for (Control * c : slot->operations) c->cancel.store(true);
            if (slot->engine) slot->engine->cancel();
        }
        yield();
    }
    slot.reset();
    log_message("info", "Model " + std::to_string(handle) + " unloaded");
}

void abort_model(int handle) {
    std::lock_guard<std::mutex> lock(registry_mutex);
    auto it = registry().find(handle);
    if (it == registry().end() || it->second->operations.empty()) return;
    for (Control * c : it->second->operations) c->cancel.store(true);
    it->second->engine->cancel();
    log_message("info", "Cancellation requested for model " + std::to_string(handle));
}

std::string model_info(int handle) {
    try {
        std::shared_ptr<Slot> slot = find_slot(handle);
        if (!slot) throw Error(kInvalidHandle, "Unknown or unloaded model handle");
        parakeet::Engine & e = *slot->engine;
        Json out = Json::object();
        out["success"] = true;
        out["loaded"] = true;
        out["modelPath"] = slot->path;
        out["modelType"] = e.model_type();
        out["backend"] = e.backend_device() == parakeet::BackendDevice::CPU ? "cpu" : "metal";
        out["device"] = e.backend_name();
        out["threads"] = slot->threads;
        return out.dump();
    } catch (const Error & e) {
        return failure(e.code, e.what());
    } catch (const std::exception & e) {
        return failure(kEngineError, e.what());
    }
}

std::string check_model(const std::string & path, const std::string & options_text) {
    try {
        install_log();
        const Options o(options_text);
        const Backend backend = backend_option(o);
        parakeet::FitOptions f;
        f.model_gguf_path = path;
        f.n_threads = static_cast<int>(o.integer("threads", 0, 0, 512));
        f.n_gpu_layers = backend.gpu_layers;
        f.backend = backend.name;
        f.audio_seconds = static_cast<float>(o.number("audioSeconds", 300, 0.1, 86400));
        f.margin_bytes = static_cast<uint64_t>(o.integer("marginBytes", 268435456, 0, 1LL << 40));
        long_form_options(o, f.long_form_window_frames, f.long_form_context_frames);
        require_cpu();
        parakeet::FitResult r;
        {
            std::lock_guard<std::mutex> lock(load_mutex);
            r = parakeet::fit_params(f);
        }
        if (r.status == parakeet::FitStatus::Error)
            throw Error(kModelLoadFailed, "Memory requirements are unavailable: " + r.reason);
        Json out = Json::object();
        out["success"] = true;
        out["fits"] = r.fits;
        out["modelType"] = r.model_type;
        out["device"] = r.device_name;
        out["requiredBytes"] = static_cast<unsigned long long>(r.ggml_required_bytes);
        out["weightsBytes"] = static_cast<unsigned long long>(r.device.weights_bytes);
        out["encoderComputeBytes"] = static_cast<unsigned long long>(r.device.encoder_compute_bytes);
        out["hostBytes"] = static_cast<unsigned long long>(r.host_bytes);
        out["report"] = r.report;
        return out.dump();
    } catch (const Error & e) {
        log_message("error", e.what());
        return failure(e.code, e.what());
    } catch (const std::bad_alloc &) {
        return failure(kOutOfMemory, "Insufficient memory");
    } catch (const std::exception & e) {
        log_message("error", e.what());
        return failure(kEngineError, e.what());
    }
}

std::string transcribe_file(int handle, const std::string & path, const std::string & options, Control & control) {
    return run(handle, options, control, [&](const Options &, const Trim & trim, const std::atomic<bool> & cancel) {
        return decode_file(path, trim, cancel);
    });
}

std::string transcribe_data(int handle, const void * data, size_t size, const std::string & options,
                            Control & control) {
    return run(handle, options, control, [&](const Options &, const Trim & trim, const std::atomic<bool> & cancel) {
        return decode_memory(data, size, trim, cancel);
    });
}

std::string transcribe_pcm(int handle, const void * data, size_t size, const std::string & options,
                           Control & control) {
    return run(handle, options, control, [&](const Options & o, const Trim & trim, const std::atomic<bool> & cancel) {
        const int rate = static_cast<int>(o.integer("sampleRate", 0, 0, 768000));
        if (rate == 0) throw Error(kInvalidOption, "Option \"sampleRate\" is required");
        const int channels = static_cast<int>(o.integer("channels", 1, 1, 254));
        return decode_pcm(data, size, rate, channels, o.text("sampleFormat", "f32"), trim, cancel);
    });
}

std::string plugin_info() {
    Json out = Json::object();
    out["version"] = TRANSCRIBE_VERSION;
    out["engine"] = "qvac-fabric-speech.cpp (Parakeet)";
    out["engineCommit"] = TRANSCRIBE_ENGINE_COMMIT;
    out["ggmlCommit"] = TRANSCRIBE_GGML_COMMIT;
    Json models = Json::array();
    models.push("TranscribePsy2-0.6B");
    models.push("TranscribePsy2-250M-EU-sub");
    out["supportedModels"] = models;
    Json backends = Json::array();
    backends.push("cpu");
#if defined(__APPLE__) && defined(__aarch64__)
    backends.push("metal");
#endif
    out["backends"] = backends;
    Json formats = Json::array();
    for (const char * f : {"wav", "flac", "mp3"}) formats.push(f);
    out["audioFormats"] = formats;
#if defined(_WIN32)
    out["platform"] = "windows";
#elif defined(__APPLE__)
    out["platform"] = "macos";
#else
    out["platform"] = "linux";
#endif
#if defined(__aarch64__) || defined(_M_ARM64)
    out["architecture"] = "arm64";
#else
    out["architecture"] = "x86_64";
#endif
    out["processorSupported"] = cpu_supported();
    return out.dump();
}

void shutdown(const std::function<void()> & yield) {
    std::vector<int> handles;
    {
        std::lock_guard<std::mutex> lock(registry_mutex);
        for (const auto & kv : registry()) handles.push_back(kv.first);
    }
    for (int handle : handles) unload_model(handle, yield);
}

}  // namespace transcribe
