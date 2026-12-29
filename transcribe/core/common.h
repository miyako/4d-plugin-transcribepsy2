// Error codes, the bounded diagnostic log and typed option readers.
#pragma once
#include "json.h"
#include <stdexcept>
#include <string>

namespace transcribe {

// Stable after the first public release; mirrored in constants.xlf.
enum ErrorCode {
    kNoError = 0,
    kInvalidHandle = -1,
    kModelLoadFailed = -2,
    kUnsupportedAudio = -3,
    kAudioDecodeFailed = -4,
    kInvalidOption = -5,
    kBusy = -6,
    kCancelled = -7,
    kEngineError = -8,
    kOutOfMemory = -9,
};

struct Error : std::runtime_error {
    int code;
    Error(int c, const std::string & message) : std::runtime_error(message), code(c) {}
};

void log_message(const std::string & level, const std::string & message);
Json log_entries();

// Unknown properties are ignored. Known properties with a wrong type or an
// out-of-range value are errors, never silently replaced by defaults.
class Options {
public:
    explicit Options(const std::string & text) {
        if (text.empty() || text == "null") return;
        if (!Json::parse(text, root_) || (root_.type != Json::Object && root_.type != Json::Null))
            throw Error(kInvalidOption, "Options must be an object");
    }
    const Json * get(const char * key) const {
        const Json * v = root_.find(key);
        return v && v->type != Json::Null ? v : nullptr;
    }
    bool boolean(const char * key, bool fallback) const {
        const Json * v = get(key);
        if (!v) return fallback;
        if (v->type != Json::Bool) bad(key, "a boolean");
        return v->b;
    }
    double number(const char * key, double fallback, double min, double max) const {
        const Json * v = get(key);
        if (!v) return fallback;
        if (v->type != Json::Number || !(v->n >= min && v->n <= max))
            bad(key, "a number between " + Json(min).dump() + " and " + Json(max).dump());
        return v->n;
    }
    long long integer(const char * key, long long fallback, long long min, long long max) const {
        const double v = number(key, static_cast<double>(fallback), static_cast<double>(min), static_cast<double>(max));
        if (v != std::floor(v)) bad(key, "an integer");
        return static_cast<long long>(v);
    }
    std::string text(const char * key, const std::string & fallback) const {
        const Json * v = get(key);
        if (!v) return fallback;
        if (v->type != Json::String) bad(key, "a text");
        return v->s;
    }

private:
    [[noreturn]] static void bad(const char * key, const std::string & expected) {
        throw Error(kInvalidOption, std::string("Option \"") + key + "\" must be " + expected);
    }
    Json root_;
};

}  // namespace transcribe
