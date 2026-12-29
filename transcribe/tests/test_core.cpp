// Native tests. With a data directory holding model.gguf and jfk.wav, real inference runs too.
#include "audio.h"
#include "common.h"
#include "transcribe.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <thread>
#include <vector>

using namespace transcribe;

static int failures = 0;
#define CHECK(x) do { if (!(x)) { ++failures; std::printf("FAIL line %d: %s\n", __LINE__, #x); } } while (0)

static Json parse(const std::string & text) {
    Json j;
    CHECK(Json::parse(text, j));
    return j;
}
static int code(const std::string & result) {
    const Json j = parse(result);
    const Json * e = j.find("error");
    return e ? static_cast<int>(e->find("code")->n) : 0;
}
static std::string text_of(const std::string & result) {
    const Json j = parse(result);
    const Json * t = j.find("text");
    if (!t) std::printf("result: %s\n", result.c_str());
    return t ? t->s : "";
}
static bool mentions_country(std::string s) {
    for (auto & c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s.find("country") != std::string::npos;
}
static int decode_error(const std::vector<unsigned char> & bytes, const Trim & trim = {}) {
    std::atomic<bool> cancel{false};
    try { decode_memory(bytes.data(), bytes.size(), trim, cancel); }
    catch (const Error & e) { return e.code; }
    return 0;
}

static std::vector<unsigned char> wav(int rate, int channels, const std::vector<int16_t> & samples) {
    std::vector<unsigned char> out;
    auto u32 = [&](uint32_t v) { for (int i = 0; i < 4; ++i) out.push_back((v >> (8 * i)) & 0xFF); };
    auto u16 = [&](uint16_t v) { out.push_back(v & 0xFF); out.push_back(v >> 8); };
    auto tag = [&](const char * t) { out.insert(out.end(), t, t + 4); };
    const uint32_t size = static_cast<uint32_t>(samples.size() * 2);
    tag("RIFF"); u32(36 + size); tag("WAVE"); tag("fmt "); u32(16); u16(1); u16(channels);
    u32(rate); u32(rate * channels * 2); u16(channels * 2); u16(16); tag("data"); u32(size);
    for (int16_t s : samples) u16(static_cast<uint16_t>(s));
    return out;
}

static double rms(const std::vector<float> & v, size_t skip) {
    double sum = 0;
    for (size_t i = skip; i + skip < v.size(); ++i) sum += v[i] * v[i];
    return std::sqrt(sum / (v.size() - 2 * skip));
}

static void audio_tests() {
    std::atomic<bool> cancel{false};
    // A 1 kHz tone keeps its level; a 12 kHz tone, above the new Nyquist, is removed.
    for (double tone : {1000.0, 12000.0}) {
        for (int rate : {44100, 48000}) {
            std::vector<int16_t> s;
            for (int i = 0; i < rate; ++i) {
                const int16_t v = static_cast<int16_t>(16000 * std::sin(2 * 3.141592653589793 * tone * i / rate));
                s.push_back(v);
                s.push_back(v);
            }
            const auto bytes = wav(rate, 2, s);
            const Audio a = decode_memory(bytes.data(), bytes.size(), Trim{}, cancel);
            CHECK(a.format == "wav" && a.source_channels == 2 && a.source_sample_rate == rate);
            CHECK(a.samples.size() >= 15999 && a.samples.size() <= 16001);
            const double level = rms(a.samples, 200);
            if (tone < 8000) CHECK(std::fabs(level - 0.345) < 0.01);
            else CHECK(level < 0.01);
        }
    }
    // Channel selection and trimming.
    std::vector<int16_t> s;
    for (int i = 0; i < 16000; ++i) { s.push_back(8192); s.push_back(-8192); }
    const auto stereo = wav(16000, 2, s);
    CHECK(std::fabs(decode_memory(stereo.data(), stereo.size(), Trim{}, cancel).samples[10]) < 1e-6);
    Trim t;
    t.channel = 2;
    t.start_seconds = 0.25;
    t.duration_seconds = 0.5;
    const Audio cut = decode_memory(stereo.data(), stereo.size(), t, cancel);
    CHECK(cut.samples.size() == 8000 && cut.samples[0] == -0.25f);
    t.channel = 3;
    CHECK(decode_error(stereo, t) == kInvalidOption);
    t.channel = 0;
    t.start_seconds = 5;
    CHECK(decode_error(stereo, t) == kInvalidOption);
    CHECK(decode_error({'n', 'o', 'p', 'e', 0, 0, 0, 0, 0, 0, 0, 0}) == kUnsupportedAudio);
    CHECK(decode_error({'R', 'I', 'F', 'F', 1, 0, 0, 0, 'W', 'A', 'V', 'E'}) == kAudioDecodeFailed);
    CHECK(decode_error(wav(16000, 1, {})) == kAudioDecodeFailed);
    // Raw PCM geometry.
    const std::vector<float> pcm(3200, 0.5f);
    CHECK(decode_pcm(pcm.data(), pcm.size() * 4, 16000, 1, "f32", Trim{}, cancel).samples.size() == 3200);
    for (size_t bad : {size_t{0}, size_t{5}}) {
        int got = 0;
        try { decode_pcm(pcm.data(), bad, 16000, 1, "f32", Trim{}, cancel); }
        catch (const Error & e) { got = e.code; }
        CHECK(got == kInvalidOption);
    }
}

static void api_tests() {
    Control control;
    CHECK(code(transcribe_file(999, "x.wav", "", control)) == kInvalidHandle);
    CHECK(code(model_info(999)) == kInvalidHandle);
    CHECK(load_model("no-such-model.gguf", "") == 0);
    CHECK(load_model("no-such-model.gguf", "{\"threads\":\"two\"}") == 0);
    CHECK(code(check_model("no-such-model.gguf", "")) == kModelLoadFailed);
    CHECK(code(check_model("no-such-model.gguf", "{\"audioSeconds\":-1}")) == kInvalidOption);
    abort_model(999);
    unload_model(999, [] {});
    CHECK(parse(plugin_info()).find("version") != nullptr);
    CHECK(!parse(log_json()).a.empty());
    Json escaped;
    CHECK(Json::parse(Json("a\"\\\n\x01 \xE5\xAE\xAE").dump(), escaped) && escaped.s == "a\"\\\n\x01 \xE5\xAE\xAE");
}

static void model_tests(const std::string & directory) {
    const std::string model = directory + "/model.gguf", audio = directory + "/jfk.wav";
    if (!std::ifstream(model, std::ios::binary)) {
        std::printf("No model in %s: inference tests skipped\n", directory.c_str());
        return;
    }
    const std::string cpu = "{\"backend\":\"cpu\",\"gpu\":false}";
    const Json fit = parse(check_model(model, cpu));
    CHECK(fit.find("success")->b && fit.find("requiredBytes")->n > 0);

    const int first = load_model(model, cpu);
    CHECK(first > 0);
    if (first <= 0) { std::printf("%s\n", log_json().c_str()); return; }
    CHECK(parse(model_info(first)).find("modelType")->s == "tdt");

    Control control;
    const std::string whole = transcribe_file(first, audio, "", control);
    std::printf("transcript: %s\n", whole.c_str());
    CHECK(mentions_country(text_of(whole)));

    std::ifstream in(audio, std::ios::binary);
    const std::vector<char> bytes((std::istreambuf_iterator<char>(in)), {});
    Control c2;
    CHECK(text_of(transcribe_data(first, bytes.data(), bytes.size(), "", c2)) == text_of(whole));

    Control c3;
    const Json timed = parse(transcribe_file(first, audio, "{\"segments\":true}", c3));
    CHECK(timed.find("success")->b && !timed.find("segments")->a.empty() && mentions_country(timed.find("text")->s));

    // Two handles at once.
    const int second = load_model(model, cpu);
    CHECK(second > first);
    std::string a, b;
    Control ca, cb;
    std::thread ta([&] { a = transcribe_file(first, audio, "", ca); });
    std::thread tb([&] { b = transcribe_file(second, audio, "", cb); });
    ta.join();
    tb.join();
    CHECK(text_of(a) == text_of(whole) && text_of(b) == text_of(whole));

    // Long form, cancellation from another thread, then unload during work.
    Control c4;
    const Audio speech = decode_file(audio, Trim{}, c4.cancel);
    std::vector<float> minutes;
    for (int i = 0; i < 9; ++i) minutes.insert(minutes.end(), speech.samples.begin(), speech.samples.end());
    Control c5;
    const std::string rate = "{\"sampleRate\":16000}";
    const std::string long_text = text_of(transcribe_pcm(first, minutes.data(), minutes.size() * 4, rate, c5));
    CHECK(long_text.size() > 6 * text_of(whole).size());

    Control c6;
    std::string cancelled;
    std::thread t6([&] { cancelled = transcribe_pcm(first, minutes.data(), minutes.size() * 4, rate, c6); });
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    abort_model(first);
    t6.join();
    CHECK(code(cancelled) == kCancelled);

    Control c7;
    std::thread t7([&] { transcribe_pcm(second, minutes.data(), minutes.size() * 4, rate, c7); });
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    unload_model(second, [] { std::this_thread::sleep_for(std::chrono::milliseconds(5)); });
    t7.join();
    CHECK(code(model_info(second)) == kInvalidHandle);

#if defined(__APPLE__) && defined(__aarch64__)
    // CI Macs are virtual machines, so an unusable GPU is reported rather than failed.
    const int gpu = load_model(model, "{\"backend\":\"metal\"}");
    if (gpu > 0) {
        Control c8;
        std::printf("metal: %s\n", transcribe_file(gpu, audio, "", c8).c_str());
    } else std::printf("metal unavailable on this machine\n");
#endif
    shutdown([] {});
}

int main(int argc, char ** argv) {
    audio_tests();
    api_tests();
    if (argc > 1) model_tests(argv[1]);
    std::printf("%d failure(s)\n", failures);
    std::fflush(stdout);
    return failures ? 1 : 0;
}
