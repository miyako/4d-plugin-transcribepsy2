// The plugin's behaviour, independent of the 4D SDK. Every result is JSON text.
#pragma once
#include <atomic>
#include <cstddef>
#include <functional>
#include <mutex>
#include <string>

namespace transcribe {

// Shared between the calling thread and the worker of one operation.
struct Control {
    std::atomic<bool> cancel{false};
    void set(const char * phase, double processed, double total) {
        std::lock_guard<std::mutex> lock(mutex_);
        phase_ = phase;
        processed_ = processed;
        total_ = total;
    }
    std::string progress(int model) const;

private:
    mutable std::mutex mutex_;
    std::string phase_ = "decode";
    double processed_ = 0, total_ = 0;
};

// Returns a positive handle, or 0 (the reason is in the log).
int load_model(const std::string & path, const std::string & options);
// yield is called while waiting for active operations to finish.
void unload_model(int handle, const std::function<void()> & yield);
std::string model_info(int handle);
std::string check_model(const std::string & path, const std::string & options);

std::string transcribe_file(int handle, const std::string & path, const std::string & options, Control & control);
std::string transcribe_data(int handle, const void * data, size_t size, const std::string & options, Control & control);
std::string transcribe_pcm(int handle, const void * data, size_t size, const std::string & options, Control & control);
std::string failure(int code, const std::string & message);

void abort_model(int handle);
std::string plugin_info();
std::string log_json();
void shutdown(const std::function<void()> & yield);

}  // namespace transcribe
