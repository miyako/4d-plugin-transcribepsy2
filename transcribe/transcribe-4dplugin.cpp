// 4D adapter. Only the calling 4D thread touches the SDK; inference runs on a
// native worker while this thread yields, reports progress and watches for abort.
#include "transcribe-4dplugin.h"

#include "common.h"
#include "transcribe.h"

#include <atomic>
#include <chrono>
#include <cstring>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#if defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#elif defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

using transcribe::Control;
using transcribe::Json;

std::string to_utf8(const PA_Unichar * text, PA_long32 length) {
    std::string out;
    for (PA_long32 i = 0; i < length; ++i) {
        unsigned cp = static_cast<unsigned short>(text[i]);
        if (cp >= 0xD800 && cp < 0xDC00 && i + 1 < length) {
            const unsigned lo = static_cast<unsigned short>(text[i + 1]);
            if (lo >= 0xDC00 && lo < 0xE000) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                ++i;
            }
        }
        if (cp >= 0xD800 && cp < 0xE000) cp = 0xFFFD;
        if (cp < 0x80) out += static_cast<char>(cp);
        else if (cp < 0x800) { out += static_cast<char>(0xC0 | (cp >> 6)); out += static_cast<char>(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }
    return out;
}

std::vector<PA_Unichar> to_utf16(const std::string & text) {
    std::vector<PA_Unichar> out;
    for (size_t i = 0; i < text.size();) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        unsigned cp = extra == 3 ? c & 0x07 : extra == 2 ? c & 0x0F : extra == 1 ? c & 0x1F : c;
        if ((c >= 0x80 && c < 0xC0) || i + extra >= text.size()) { cp = 0xFFFD; extra = 0; }
        for (int k = 1; k <= extra; ++k) cp = (cp << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3F);
        i += extra + 1;
        if (cp < 0x10000) out.push_back(static_cast<PA_Unichar>(cp));
        else {
            cp -= 0x10000;
            out.push_back(static_cast<PA_Unichar>(0xD800 + (cp >> 10)));
            out.push_back(static_cast<PA_Unichar>(0xDC00 + (cp & 0x3FF)));
        }
    }
    out.push_back(0);
    return out;
}

std::string text_parameter(PA_PluginParameters params, short index) {
    PA_Unistring * s = PA_GetStringParameter(params, index);
    return s ? to_utf8(PA_GetUnistring(s), PA_GetUnistringLength(s)) : std::string();
}

// Accepts POSIX or Windows paths, and on macOS the HFS paths that 4D produces.
std::string path_parameter(PA_PluginParameters params, short index) {
    std::string path = text_parameter(params, index);
#if defined(__APPLE__)
    if (!path.empty() && path[0] != '/' && path.find(':') != std::string::npos) {
        CFStringRef hfs = CFStringCreateWithCString(kCFAllocatorDefault, path.c_str(), kCFStringEncodingUTF8);
        CFURLRef url = hfs ? CFURLCreateWithFileSystemPath(kCFAllocatorDefault, hfs, kCFURLHFSPathStyle, false) : nullptr;
        char buffer[4096];
        if (url && CFURLGetFileSystemRepresentation(url, true, reinterpret_cast<UInt8 *>(buffer), sizeof(buffer)))
            path = buffer;
        if (url) CFRelease(url);
        if (hfs) CFRelease(hfs);
    }
#endif
    return path;
}

std::string object_parameter(PA_PluginParameters params, short index) {
    PA_ObjectRef object = PA_GetObjectParameter(params, index);
    if (!object) return "{}";
    PA_Variable args[1];
    std::memset(args, 0, sizeof(args));
    PA_SetObjectVariable(&args[0], object);
    PA_Variable result = PA_ExecuteCommandByID(1217, args, 1);  // JSON Stringify
    std::string json = "{}";
    if (PA_GetVariableKind(result) == eVK_Unistring) {
        PA_Unistring s = PA_GetStringVariable(result);
        json = to_utf8(PA_GetUnistring(&s), PA_GetUnistringLength(&s));
    }
    PA_ClearVariable(&result);
    return json;
}

std::vector<unsigned char> blob_parameter(PA_PluginParameters params, short index) {
    std::vector<unsigned char> data;
    PA_Handle handle = PA_GetBlobHandleParameter(params, index);
    if (!handle) return data;
    const PA_long32 size = PA_GetHandleSize(handle);
    if (size > 0) {
        const char * bytes = PA_LockHandle(handle);
        data.assign(bytes, bytes + size);
        PA_UnlockHandle(handle);
    }
    return data;
}

// The runtime takes ownership of the string given to JSON Parse.
PA_Variable json_parse(const std::string & json, PA_VariableKind kind) {
    std::vector<PA_Unichar> wide = to_utf16(json);
    PA_Unistring text = PA_CreateUnistring(wide.data());
    PA_Variable args[2];
    std::memset(args, 0, sizeof(args));
    PA_SetStringVariable(&args[0], &text);
    PA_SetLongintVariable(&args[1], kind);
    return PA_ExecuteCommandByID(1218, args, 2);
}

void return_object(PA_PluginParameters params, const std::string & json) {
    PA_Variable result = json_parse(json, eVK_Object);
    PA_ReturnObject(params, PA_GetObjectVariable(result));
}

// Calls the project method; returns true when it asks to stop.
bool report_progress(PA_long32 method, const std::string & event) {
    PA_Variable argument = json_parse(event, eVK_Object);
    PA_Variable result = PA_ExecuteMethodByID(method, &argument, 1);
    const bool stop = PA_GetVariableKind(result) == eVK_Boolean && PA_GetBooleanVariable(result) != 0;
    PA_ClearVariable(&result);
    PA_ClearVariable(&argument);
    return stop;
}

void yield_to_4d() { PA_PutProcessToSleep(PA_GetCurrentProcessNumber(), 1); }

// Runs work on a native thread while the 4D process keeps yielding.
void run_on_worker(const std::function<void()> & work, const std::function<void()> & while_waiting) {
    std::atomic<bool> done{false};
    std::thread worker;
    try {
        worker = std::thread([&] {
            work();  // the core functions do not throw
            done.store(true);
        });
    } catch (...) {
        work();
        return;
    }
    while (!done.load()) {
        yield_to_4d();
        while_waiting();
    }
    worker.join();
}

void transcribe_command(PA_PluginParameters params, PA_long32 selector) {
    const int handle = PA_GetLongParameter(params, 1);
    std::string path;
    std::vector<unsigned char> data;
    if (selector == kTranscribeFile) path = path_parameter(params, 2);
    else data = blob_parameter(params, 2);
    const std::string options = object_parameter(params, 3);

    PA_long32 method = 0;
    long long interval = 250;
    try {
        const transcribe::Options o(options);
        const std::string name = o.text("onProgress", "");
        interval = o.integer("progressInterval", 250, 10, 60000);
        if (!name.empty()) {
            std::vector<PA_Unichar> wide = to_utf16(name);
            method = PA_GetMethodID(wide.data());
            if (method <= 0)
                throw transcribe::Error(transcribe::kInvalidOption, "Unknown onProgress method: " + name);
        }
    } catch (const transcribe::Error & e) {
        return_object(params, transcribe::failure(e.code, e.what()));
        return;
    }

    Control control;
    std::string result;
    auto last = std::chrono::steady_clock::now() - std::chrono::milliseconds(interval);
    run_on_worker(
        [&] {
            if (selector == kTranscribeFile)
                result = transcribe::transcribe_file(handle, path, options, control);
            else if (selector == kTranscribeData)
                result = transcribe::transcribe_data(handle, data.data(), data.size(), options, control);
            else
                result = transcribe::transcribe_pcm(handle, data.data(), data.size(), options, control);
        },
        [&] {
            // Repeating the abort covers a request that raced the start of inference.
            if (PA_IsProcessDying()) control.cancel.store(true);
            if (control.cancel.load()) transcribe::abort_model(handle);
            if (method > 0 && !control.cancel.load()
                && std::chrono::steady_clock::now() - last >= std::chrono::milliseconds(interval)) {
                last = std::chrono::steady_clock::now();
                if (report_progress(method, control.progress(handle))) control.cancel.store(true);
            }
        });
    return_object(params, result);
}

// ggml keeps threads and Metal objects for the life of the process.
void pin_module() {
#if defined(__APPLE__)
    Dl_info info;
    if (dladdr(reinterpret_cast<const void *>(&PluginMain), &info) && info.dli_fname)
        dlopen(info.dli_fname, RTLD_LAZY | RTLD_NOLOAD | RTLD_NODELETE);
#elif defined(_WIN32)
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                       reinterpret_cast<LPCWSTR>(&PluginMain), &module);
#endif
}

void shut_down() {
    transcribe::shutdown([] { std::this_thread::sleep_for(std::chrono::milliseconds(5)); });
}

void dispatch(PA_long32 selector, PA_PluginParameters params) {
    switch (selector) {
        case kInitPlugin:
        case kServerInitPlugin:
            pin_module();
            break;
        case kDeinitPlugin:
        case kServerDeinitPlugin:
            shut_down();
            break;
        case kLoadModel: {
            const std::string path = path_parameter(params, 1);
            const std::string options = object_parameter(params, 2);
            int handle = 0;
            run_on_worker([&] { handle = transcribe::load_model(path, options); }, [] {});
            PA_ReturnLong(params, handle);
            break;
        }
        case kUnloadModel:
            transcribe::unload_model(PA_GetLongParameter(params, 1), yield_to_4d);
            break;
        case kGetModelInfo:
            return_object(params, transcribe::model_info(PA_GetLongParameter(params, 1)));
            break;
        case kCheckModel: {
            const std::string path = path_parameter(params, 1);
            const std::string options = object_parameter(params, 2);
            std::string result;
            run_on_worker([&] { result = transcribe::check_model(path, options); }, [] {});
            return_object(params, result);
            break;
        }
        case kTranscribeFile:
        case kTranscribeData:
        case kTranscribePCM:
            transcribe_command(params, selector);
            break;
        case kAbort:
            transcribe::abort_model(PA_GetLongParameter(params, 1));
            break;
        case kGetInfo:
            return_object(params, transcribe::plugin_info());
            break;
        case kGetLog: {
            PA_Variable result = json_parse(transcribe::log_json(), eVK_Collection);
            PA_ReturnCollection(params, PA_GetCollectionVariable(result));
            break;
        }
    }
}

}  // namespace

void PluginMain(PA_long32 selector, PA_PluginParameters params) {
    try {
        dispatch(selector, params);
    } catch (const std::exception & e) {
        transcribe::log_message("error", e.what());
    } catch (...) {
        transcribe::log_message("error", "Unexpected plugin error");
    }
}
