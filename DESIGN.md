# TranscribePsy2 4D Plugin
## Complete Developer Implementation Specification

**Project:** 4D TranscribePsy2 Plugin  
**Suggested repository:** `4d-plugin-transcribepsy2`  
**Plugin theme:** `Transcribe`  
**Target platforms:** Windows x64 and macOS Universal (arm64 + x86_64)  
**Language:** C++17  
**Specification date:** December 16, 2026  
**Version target:** 1.0.0

---

# 1. Project objective

Develop a native 4D plugin that provides offline speech-to-text transcription using the TranscribePsy2 family of speech recognition models.

The plugin must integrate the C++ inference engine from:

https://github.com/tetherto/qvac-fabric-speech.cpp

It must follow the project structure, conventions, build configuration, testing requirements and distribution pipeline defined by:

https://github.com/miyako/4d-plugin-template

Model documentation:

https://huggingface.co/blog/qvac/transcribepsy2

The result must be a production-quality native 4D plugin that allows 4D developers to load a TranscribePsy2 GGUF model and transcribe audio directly from 4D code.

The plugin must work entirely offline after installation and model acquisition.

## 1.1 Primary objectives

- Provide native speech transcription inside 4D.
- Support both TranscribePsy2 model variants.
- Support Windows x64.
- Support macOS Universal, including Intel and Apple Silicon.
- Use CPU inference on both platforms.
- Support Apple's Metal backend on Apple Silicon.
- Minimize external runtime dependencies.
- Statically link the inference engine and its dependencies wherever practical.
- Provide a consistent API across platforms.
- Support long recordings without unbounded memory consumption.
- Provide cancellation and progress reporting.
- Produce signed binaries suitable for normal 4D deployment.

## 1.2 Version 1 scope

Version 1 must implement:

1. Model loading and unloading.
2. Model information and backend information.
3. Model memory preflight.
4. File transcription.
5. Encoded audio BLOB transcription.
6. Raw PCM BLOB transcription.
7. Audio decoding and resampling.
8. Long-form transcription.
9. Cancellation.
10. Optional progress callbacks.
11. Optional timed segments, provided the engine API supports them.
12. Version and diagnostic information.
13. Native tests and 4D integration tests.
14. Signed Windows and macOS releases.

## 1.3 Explicitly out of scope

Do not implement the following in version 1:

- Live microphone recording.
- Real-time streaming transcription.
- Speaker diarization.
- Speaker identification.
- Text-to-speech.
- Music generation.
- Whisper.
- Core ML sidecar models.
- CUDA.
- Windows Vulkan.
- Automatic model downloading.
- Model conversion or quantization.
- Japanese speech recognition.

These features must not introduce unnecessary dependencies or complicate the initial implementation.

They may be considered for future releases.

---

# 2. Technology and model research

## 2.1 Inference engine

Use the Parakeet C++ engine from `qvac-fabric-speech.cpp`.

The plugin must integrate the native C++ API:

```cpp
#include <parakeet/parakeet.h>
```

The principal interface is based on:

```cpp
parakeet::EngineOptions options;

options.model_gguf_path = modelPath;
options.n_threads = threadCount;

parakeet::Engine engine(options);

auto result = engine.transcribe(audioPath);

std::string transcript = result.text;
```

The actual implementation must use the exact declarations and supported methods in the pinned upstream source revision.

Do not assume that illustrative code in this specification is an exact representation of every upstream method signature.

The preferred implementation is to use:

- `parakeet::Engine`
- `parakeet::EngineOptions`
- `Engine::transcribe_samples()`
- `Engine::cancel()`
- `parakeet::fit_params()`
- `parakeet_log_set()`

Use the actual public API documented by the selected source revision.

### Important implementation requirements

- Do not execute the `parakeet` command-line program.
- Do not use subprocesses for inference.
- Do not introduce Python, PyTorch, NeMo or ONNX Runtime as runtime dependencies.
- Do not implement a separate inference engine.
- Do not duplicate functionality already available through the Parakeet API.

The plugin should be a thin native adapter between the 4D SDK and Parakeet.

## 2.2 Supported models

The plugin must support both official TranscribePsy2 GGUF model families.

### Model A: TranscribePsy2-0.6B

| Property | Value |
|---|---|
| Model | TranscribePsy2-0.6B |
| Parameters | Approximately 627 million |
| Languages | 25 European languages |
| Recommended quantization | Q8_0 |
| Q8_0 size | Approximately 715 MiB |
| Q5_0 size | Approximately 492 MiB |
| Q4_0 size | Approximately 411 MiB |
| Architecture | Parakeet TDT / FastConformer |
| Format | GGUF |

Supported languages:

Bulgarian, Croatian, Czech, Danish, Dutch, English, Estonian, Finnish, French, German, Greek, Hungarian, Italian, Latvian, Lithuanian, Maltese, Polish, Portuguese, Romanian, Russian, Slovak, Slovenian, Spanish, Swedish and Ukrainian.

Model repository:

https://huggingface.co/qvac/TranscribePsy2-0.6B-ggufs

### Model B: TranscribePsy2-250M-EU-sub

| Property | Value |
|---|---|
| Model | TranscribePsy2-250M-EU-sub |
| Parameters | Approximately 254 million |
| Languages | 8 European languages |
| Recommended quantization | Q8_0 |
| Q8_0 size | Approximately 291 MiB |
| Q5_0 size | Approximately 211 MiB |
| Q4_0 size | Approximately 180 MiB |
| Architecture | Parakeet TDT |
| Format | GGUF |

Supported languages:

- Dutch
- English
- French
- German
- Italian
- Polish
- Portuguese
- Spanish

Model repository:

https://huggingface.co/qvac/TranscribePsy2-250M-EU-sub-ggufs

### Model selection

The user supplies the model file path when loading the model.

Do not embed model weights in the plugin.

The plugin must not assume that the model filename identifies its architecture or capabilities. Inspect the GGUF metadata and let the engine validate the actual model.

Both models and their published quantizations should be supported where compatible with the pinned engine revision.

Q8_0 should be the recommended default for quality.

Q5_0 and Q4_0 should be documented as lower-memory alternatives.

## 2.3 Critical compatibility qualification

Although the TranscribePsy2 models are designed for the QVAC Parakeet engine, the developer must explicitly verify compatibility against the selected upstream commits.

Do not treat architectural similarity as sufficient proof of compatibility.

The initial technical spike must verify:

1. Both GGUF model variants load successfully.
2. The engine recognizes the TDT architecture.
3. GGUF metadata is interpreted correctly.
4. Tokenizer and vocabulary information is valid.
5. CPU inference works.
6. Metal inference works on Apple Silicon.
7. Transcription results are consistent with the upstream CLI.
8. Long recordings work correctly.
9. Every advertised language is tested.
10. Quantized variants load correctly.

If compatibility requires an upstream change, implement or contribute the necessary engine fix before declaring the model supported.

Record the exact tested upstream revisions.

## 2.4 Model limitations

Version 1 must provide verbatim transcription.

Do not expose a `cleanMode` option unless a supported implementation is demonstrated in the GGUF engine.

Do not promise speaker labels.

Do not promise word-level timestamps unless the engine actually supplies them.

The model's published language support must be reflected accurately in the documentation.

---

# 3. Overall architecture

Implement the following architecture:

```text
                  4D Application
                        |
                  4D Methods
                        |
                 4D Plugin SDK
                        |
              Transcribe.4DX / bundle
                        |
                 Plugin Adapter
                        |
                 Model Manager
                        |
                  Handle Registry
                        |
                Audio Processing
                        |
                 Parakeet Adapter
                        |
                  parakeet::Engine
                        |
                       ggml
                        |
             +----------+----------+
             |                     |
           CPU                    GPU
             |                     |
       Windows/macOS          Apple Metal
             |                     |
             +----------+----------+
                        |
                TranscribePsy2
                     GGUF
```

## 3.1 Main components

Organize the implementation into the following logical modules.

### Plugin entry point

Responsible for:

- `PluginMain`.
- Command selector dispatch.
- 4D SDK integration.
- Parameter extraction.
- Result construction.
- Plugin initialization and shutdown.

### Model manager

Responsible for:

- Model creation.
- Model handle allocation.
- Model lookup.
- Model information.
- Model unloading.
- Resource ownership.
- Cancellation coordination.

### Audio processor

Responsible for:

- Audio file decoding.
- Encoded BLOB decoding.
- Raw PCM interpretation.
- Channel selection and downmixing.
- Resampling.
- Audio trimming.
- Input validation.

### Parakeet adapter

Responsible for:

- Creating `EngineOptions`.
- Constructing the engine.
- Mapping plugin options to engine options.
- Executing transcription.
- Collecting transcription results.
- Mapping engine exceptions to plugin errors.

### Logging subsystem

Responsible for:

- Collecting engine logs.
- Collecting plugin diagnostics.
- Buffering messages.
- Exposing logs through a 4D command.

### Platform backend

Responsible for:

- CPU backend.
- Metal backend on supported macOS hardware.
- Backend enumeration.
- Backend validation.

---

# 4. 4D command interface

The plugin must expose a consistent and stable 4D API.

Use the theme:

`Transcribe`

Use the following command names and signatures as the version 1 interface.

All commands must follow the syntax and parameter conventions of the official 4D Plugin SDK and the pinned plugin-template revision.

## 4.1 Command overview

| # | 4D command | Return type | Purpose |
|---|---|---|---|
| 1 | `Transcribe Load model` | Longint | Load a GGUF model |
| 2 | `Transcribe UNLOAD MODEL` | None | Release a model |
| 3 | `Transcribe Get model info` | Object | Get loaded model information |
| 4 | `Transcribe Check model` | Object | Estimate memory requirements |
| 5 | `Transcribe File` | Object | Transcribe an audio file |
| 6 | `Transcribe Data` | Object | Transcribe encoded audio BLOB |
| 7 | `Transcribe PCM` | Object | Transcribe raw PCM BLOB |
| 8 | `Transcribe ABORT` | None | Cancel current transcription |
| 9 | `Transcribe Get info` | Object | Get plugin and engine information |
| 10 | `Transcribe Get log` | Collection | Retrieve diagnostic logs |

The command order in `manifest.json` determines the command selector.

Once released, do not reorder existing commands. Add new commands at the end.

## 4.2 Proposed manifest

Use the following as the initial manifest specification:

```json
{
  "name": "transcribe",
  "id": 23510,
  "commands": [
    {
      "theme": "Transcribe",
      "syntax": "Transcribe Load model(&T;&J):L",
      "threadSafe": false
    },
    {
      "theme": "Transcribe",
      "syntax": "Transcribe UNLOAD MODEL(&L)",
      "threadSafe": false
    },
    {
      "theme": "Transcribe",
      "syntax": "Transcribe Get model info(&L):J",
      "threadSafe": false
    },
    {
      "theme": "Transcribe",
      "syntax": "Transcribe Check model(&T;&J):J",
      "threadSafe": false
    },
    {
      "theme": "Transcribe",
      "syntax": "Transcribe File(&L;&T;&J):J",
      "threadSafe": false
    },
    {
      "theme": "Transcribe",
      "syntax": "Transcribe Data(&L;&O;&J):J",
      "threadSafe": false
    },
    {
      "theme": "Transcribe",
      "syntax": "Transcribe PCM(&L;&O;&J):J",
      "threadSafe": false
    },
    {
      "theme": "Transcribe",
      "syntax": "Transcribe ABORT(&L)",
      "threadSafe": false
    },
    {
      "theme": "Transcribe",
      "syntax": "Transcribe Get info:J",
      "threadSafe": false
    },
    {
      "theme": "Transcribe",
      "syntax": "Transcribe Get log:C",
      "threadSafe": false
    }
  ]
}
```

The initial `threadSafe` values are deliberately conservative.

Change them to `true` only after the full thread-safety audit described in section 9 has passed and the actual 4D SDK behavior has been verified.

Do not mark commands thread-safe merely because the plugin uses mutexes.

## 4.3 Model loading

Syntax:

```4d
$model:=Transcribe Load model($modelPath; $options)
```

Parameters:

- `$modelPath`: Text containing the platform-native path to the GGUF model.
- `$options`: Optional Object.

Returns:

- Positive Longint: valid model handle.
- Zero: model loading failed.

The developer must ensure that loading errors are available through the plugin diagnostic log and, where appropriate, an associated error retrieval mechanism. Do not silently discard the engine's exception message.

The model handle must never expose a raw C++ pointer.

## 4.4 Model unloading

Syntax:

```4d
Transcribe UNLOAD MODEL($model)
```

The command must:

1. Validate the handle.
2. Prevent new operations from acquiring the model.
3. Request cancellation of active inference.
4. Wait for active operations to finish safely.
5. Destroy the engine only after all operations have completed.
6. Remove the handle from the registry.
7. Release associated resources.

An invalid or already-unloaded handle must not crash 4D.

## 4.5 Model information

Syntax:

```4d
$info:=Transcribe Get model info($model)
```

Return an Object containing:

```json
{
  "success": true,
  "modelPath": "/Models/transcribepsy2-0.6b-q8_0.gguf",
  "modelType": "tdt",
  "backend": "metal",
  "device": "MTL0",
  "threads": 8,
  "loaded": true
}
```

Include additional information when the engine provides it.

Do not invent model properties based solely on the filename.

## 4.6 Memory preflight

Syntax:

```4d
$fit:=Transcribe Check model($modelPath; $options)
```

This command must use `parakeet::fit_params()` or the equivalent supported API in the pinned engine revision.

It must inspect GGUF metadata without loading the model weights into memory.

Return:

```json
{
  "success": true,
  "fits": true,
  "modelType": "tdt",
  "device": "CPU",
  "requiredBytes": 0,
  "weightsBytes": 0,
  "encoderComputeBytes": 0,
  "hostBytes": 0,
  "report": ""
}
```

The numeric values above illustrate the result structure, not fixed expected values.

Options:

| Option | Type | Default |
|---|---|---|
| `audioSeconds` | Real | 300 |
| `marginBytes` | Longint | 268435456 |
| `threads` | Integer | 0 |
| `backend` | Text | `auto` |
| `gpu` | Boolean | True |

The command must report when memory information is unavailable rather than returning misleading estimates.

## 4.7 File transcription

Syntax:

```4d
$result:=Transcribe File($model; $audioPath; $options)
```

This is the primary transcription command.

It must:

1. Validate the model handle.
2. Open the audio file.
3. Decode the audio.
4. Convert it to the internal audio format.
5. Resample to 16 kHz if necessary.
6. Convert to mono.
7. Apply optional trimming.
8. Execute Parakeet transcription.
9. Collect timings and optional segments.
10. Return a result Object.

## 4.8 Encoded audio BLOB transcription

Syntax:

```4d
$result:=Transcribe Data($model; $audioBlob; $options)
```

Accept encoded audio data in a 4D BLOB.

The plugin must decode the BLOB in memory without requiring a temporary file.

The supported format matrix must be documented and tested.

Use the same decoding and preprocessing implementation as the file transcription command wherever possible.

## 4.9 Raw PCM transcription

Syntax:

```4d
$result:=Transcribe PCM($model; $pcmBlob; $options)
```

This command accepts raw interleaved PCM samples.

Options:

| Option | Type | Default |
|---|---|---|
| `sampleRate` | Integer | Required |
| `channels` | Integer | 1 |
| `sampleFormat` | Text | `f32` |
| `channel` | Text or Integer | `mix` |

Supported formats:

- `f32`: little-endian Float32.
- `s16`: little-endian signed 16-bit integer.

The plugin must validate the BLOB length, sample geometry, channel count and sample rate.

Convert the resulting samples into 16 kHz mono Float32 before passing them to the engine.

## 4.10 Cancellation

Syntax:

```4d
Transcribe ABORT($model)
```

The command must call the engine's documented cancellation method.

Cancellation must work while another 4D process is executing transcription on the same model handle.

Do not acquire the inference mutex before requesting cancellation.

The engine's documented thread-safety guarantees for `cancel()` must be confirmed against the pinned source revision.

---

# 5. Options specification

All option objects are optional unless otherwise stated.

Unknown properties should be ignored for forward compatibility.

Known properties with incorrect types or invalid values must return an appropriate error.

Do not silently replace invalid values with defaults.

## 5.1 Model loading options

Example:

```4d
$options:=New object(\
    "threads"; 8;\
    "backend"; "auto";\
    "gpu"; True;\
    "prewarm"; False;\
    "prewarmSeconds"; 1.0;\
    "verbose"; False)
```

| Property | Type | Default | Description |
|---|---|---|---|
| `threads` | Integer | 0 | 0 selects engine default |
| `backend` | Text | `auto` | `auto`, `cpu`, `metal` |
| `gpu` | Boolean | True | Enable supported GPU offloading |
| `prewarm` | Boolean | False | Preinitialize inference resources |
| `prewarmSeconds` | Real | 1.0 | Duration for prewarming if supported |
| `verbose` | Boolean | False | Enable detailed engine logging |
| `longFormWindowSeconds` | Real | 0 | Use model default when zero |
| `longFormOverlap` | Real | 0 | Use model default when zero |

For the Windows version 1 build, only CPU is available.

For macOS:

- `auto` selects an available supported backend.
- `cpu` forces CPU.
- `metal` requests Metal on Apple Silicon.

An explicitly requested but unavailable backend must fail with a clear error. Never silently substitute CPU for an explicitly requested Metal backend.

The actual mapping between these options and the engine's `EngineOptions` must be verified against upstream headers.

## 5.2 Transcription options

Example:

```4d
$options:=New object(\
    "segments"; True;\
    "segmentSeconds"; 1.0;\
    "startSeconds"; 0;\
    "durationSeconds"; 0;\
    "channel"; "mix";\
    "progressInterval"; 250)
```

| Property | Type | Default | Description |
|---|---|---|---|
| `segments` | Boolean | False | Request timed segments |
| `segmentSeconds` | Real | 1.0 | Segment duration when supported |
| `startSeconds` | Real | 0 | Start position |
| `durationSeconds` | Real | 0 | Duration; zero means entire recording |
| `channel` | Text/Integer | `mix` | Downmix or select channel |
| `onProgress` | Text | Empty | Optional 4D project method |
| `progressInterval` | Integer | 250 | Progress callback interval in milliseconds |

The `segments` option must only be enabled when the actual engine implementation can provide meaningful segment boundaries.

Do not manufacture word-level timestamps.

---

# 6. Result object specification

All transcription commands must return a consistent Object structure.

## 6.1 Successful transcription

```json
{
  "success": true,
  "cancelled": false,
  "text": "Good morning. How are you?",
  "segments": [
    {
      "text": "Good morning.",
      "start": 0.0,
      "end": 1.2,
      "startsWord": true
    },
    {
      "text": "How are you?",
      "start": 1.2,
      "end": 2.4,
      "startsWord": true
    }
  ],
  "audio": {
    "format": "wav",
    "sourceSampleRate": 44100,
    "sourceChannels": 2,
    "durationSeconds": 2.4
  },
  "timing": {
    "audioDecodeMs": 4.1,
    "preprocessMs": 6.0,
    "encoderMs": 88.2,
    "decoderMs": 9.7,
    "totalMs": 108.0,
    "realTimeFactor": 0.045
  },
  "backend": "CPU",
  "encoderFrames": 30
}
```

Optional fields may be omitted when the underlying engine does not expose them.

If segment information is unavailable, return an empty collection.

The `text` field must always contain the complete transcript on success.

## 6.2 Failed transcription

```json
{
  "success": false,
  "cancelled": false,
  "error": {
    "code": -3,
    "message": "Unsupported audio format"
  }
}
```

## 6.3 Cancelled transcription

```json
{
  "success": false,
  "cancelled": true,
  "error": {
    "code": -7,
    "message": "Transcription cancelled"
  }
}
```

Do not return partial text as a complete transcript.

If the engine provides valid partial results, they may be exposed through a separate explicitly documented field in a future revision.

## 6.4 Result consistency

All transcription commands must use the same result-building function.

This avoids differences between file, encoded BLOB and PCM transcription.

All errors must be represented in a stable and documented manner.

---

# 7. Error codes and constants

Create a `constants.xlf` file using the `Transcribe` theme.

Proposed error constants:

| Constant | Value | Meaning |
|---|---:|---|
| Transcribe no error | 0 | Success |
| Transcribe invalid handle | -1 | Unknown or unloaded handle |
| Transcribe model load failed | -2 | Model loading failure |
| Transcribe unsupported audio | -3 | Unsupported format |
| Transcribe audio decode failed | -4 | Invalid or corrupt audio |
| Transcribe invalid option | -5 | Invalid parameter |
| Transcribe busy | -6 | Model is being unloaded or unavailable |
| Transcribe cancelled | -7 | Operation cancelled |
| Transcribe engine error | -8 | Inference engine error |
| Transcribe out of memory | -9 | Insufficient memory |

Also expose string constants for:

- `auto`
- `cpu`
- `metal`
- `f32`
- `s16`

The error codes must remain stable after the first public release.

Every error must include a human-readable explanation.

Never allow a C++ exception to escape through the 4D plugin boundary.

---

# 8. Audio processing architecture

The Parakeet engine expects 16 kHz mono audio.

The plugin must provide the conversion layer.

Do not require 4D developers to preprocess ordinary recordings.

## 8.1 Internal audio format

All audio must be converted to:

| Property | Required value |
|---|---|
| Sample rate | 16,000 Hz |
| Channels | 1 |
| Sample format | Float32 |
| Layout | Mono |
| Byte order | Native Float32 representation |

## 8.2 Audio decoder

Use a common cross-platform decoder.

The preferred implementation is `miniaudio`.

Repository:

https://github.com/mackron/miniaudio

Use it in a reduced configuration without audio-device or playback functionality.

Suggested compile-time exclusions:

```cpp
#define MA_NO_DEVICE_IO
#define MA_NO_ENGINE
#define MA_NO_NODE_GRAPH
#define MA_NO_GENERATION
```

Verify the exact configuration against the selected miniaudio release.

Use:

- `ma_decoder_init_file`
- `ma_decoder_init_memory`
- `ma_data_converter`

as appropriate for the selected version.

The decoder must support a consistent cross-platform set of audio formats.

Initial target formats:

- WAV
- FLAC
- MP3

Do not advertise a format until its decoder implementation has been verified on both operating systems.

For version 1:

- AAC/M4A, MP4 audio, ALAC, CAF and AIFF are optional macOS-only additions through AudioToolbox.
- Windows AAC/M4A support is deferred.
- OGG Vorbis and Opus are deferred.
- Video container decoding is out of scope.

If miniaudio cannot decode a required format reliably, evaluate another small statically linkable decoder before introducing a large multimedia dependency.

## 8.3 Resampling

The audio processor must convert any supported source sample rate to 16 kHz.

It must also handle:

- Mono audio.
- Stereo audio.
- Multichannel audio where supported.
- Channel selection.
- Channel downmixing.
- Silent input.
- Very short recordings.
- Truncated or malformed files.

Use a well-tested resampler.

The initial implementation may use miniaudio's data converter.

If testing identifies unacceptable transcription accuracy loss, replace the resampling implementation with SpeexDSP or another validated high-quality resampler.

Resampler quality must be measured against reference audio rather than judged solely by execution speed.

## 8.4 Audio trimming

Support:

- `startSeconds`
- `durationSeconds`

Validate both values.

Reject negative values and out-of-range combinations.

Perform trimming before inference.

## 8.5 Memory considerations

Do not unnecessarily retain multiple copies of the complete audio recording.

Use streaming file decoding where practical.

Avoid retaining decoded source samples and converted samples simultaneously for long recordings unless required.

Measure peak memory with recordings of at least 10 and 30 minutes.

---

# 9. Threading, concurrency and lifecycle

This is one of the most important parts of the implementation.

A native speech engine can consume significant CPU, memory and GPU resources. Incorrect threading or resource destruction can crash the entire 4D process.

Follow the 4D plugin-template threading guidance exactly.

## 9.1 Model handle registry

Use a registry similar to:

```cpp
std::map<
    int32_t,
    std::shared_ptr<ModelSlot>
> modelRegistry;

std::mutex registryMutex;
```

Each `ModelSlot` should contain:

- A Parakeet engine instance.
- A mutex for inference serialization.
- A cancellation state.
- An unloading state.
- Model metadata.
- Backend information.
- Active operation tracking.

Never expose native pointers to 4D.

Use positive Longint handles.

## 9.2 Engine concurrency

A single Parakeet engine must not be used for simultaneous inference calls unless upstream explicitly documents that behavior.

For version 1:

- Serialize inference on each model handle.
- Permit independent model handles to execute independently, subject to verified global engine safety.
- Document the memory cost of loading multiple models.

Do not implement a shared global engine singleton.

Do not create an automatic model pool without a demonstrated need.

## 9.3 Native worker execution

Inference must not perform 4D SDK operations from a background thread.

The recommended execution model is:

1. The calling 4D process validates arguments.
2. The plugin acquires a safe reference to the model slot.
3. The plugin starts a native worker thread.
4. The worker performs audio decoding and inference.
5. The worker places progress and result information into thread-safe queues.
6. The calling process handles progress callbacks.
7. The calling process waits using the documented 4D yielding mechanisms.
8. The worker is joined.
9. The calling process creates the final 4D Object.
10. The command returns.

Use the exact process-yielding and SDK mechanisms documented by the pinned 4D plugin template and SDK.

Do not call `PA_*` functions from the inference worker.

If native thread creation fails, return a controlled error or use a documented safe fallback. Never leave a joinable unmanaged thread.

## 9.4 Cancellation

The engine's `cancel()` method must be called from the cancellation command without waiting for the inference mutex.

Cancellation must be testable from a second 4D process.

The worker must observe cancellation and exit safely.

## 9.5 Unloading

The engine destructor must never run concurrently with an inference call.

Unloading must:

1. Mark the model as unloading.
2. Reject new operations.
3. Request cancellation.
4. Wait for active operations.
5. Join native workers.
6. Destroy the engine.
7. Remove the handle.

Use shared ownership or an equivalent lifetime-safe mechanism.

## 9.6 Plugin shutdown

Implement safe cleanup in:

- `kDeinitPlugin`
- `kServerDeinitPlugin`

Cancel active operations, join workers and release resources before shutdown.

If the upstream engine has background threads or backend objects that may outlive normal plugin calls, investigate whether module pinning is necessary.

Do not introduce platform-specific module pinning without documenting why it is required and verifying the behavior in a real 4D host.

## 9.7 Preemptive execution

The final plugin should support preemptive 4D execution where the SDK and engine permit it.

However, `threadSafe: true` is a contract, not a performance hint.

Before enabling it:

- Audit ggml global state.
- Audit Parakeet global state.
- Audit logging callbacks.
- Audit backend initialization.
- Audit handle access.
- Audit cancellation.
- Audit engine destruction.
- Verify concurrent model creation and unloading.

Use `threadSafe: true` only after all relevant operations have been validated.

The recommended application usage pattern is to run long transcription tasks in 4D worker processes rather than blocking the user interface.

---

# 10. Progress reporting

Support an optional project method specified by `onProgress`.

Example:

```4d
#DECLARE($event : Object)->$abort : Boolean

$abort:=Storage.ui.cancelRequested
```

The callback should receive an Object containing available information:

```json
{
  "model": 1,
  "phase": "transcribe",
  "processedSeconds": 30,
  "totalSeconds": 120
}
```

Possible phases:

- `decode`
- `preprocess`
- `transcribe`

Additional segment information may be provided if supported.

Returning `True` requests cancellation.

Progress callbacks must be executed through the supported 4D SDK mechanism on the appropriate 4D process.

The native inference thread must never call the 4D method directly.

Progress reporting is optional. Transcription must work without it.

---

# 11. Logging and diagnostics

Install the Parakeet logging callback using the supported API:

```cpp
parakeet_log_set(callback, userData);
```

The callback must not invoke the 4D SDK.

Use a bounded, thread-safe ring buffer.

Recommended capacity: 1,000 messages.

The log must include:

- Plugin initialization.
- Engine initialization.
- Model loading.
- Backend selection.
- Audio decoding.
- Transcription start and completion.
- Cancellation.
- Engine errors.
- Unloading.
- Shutdown.

Do not log audio contents or complete transcripts by default.

Expose diagnostic information through:

```4d
$info:=Transcribe Get info
$logs:=Transcribe Get log
```

`Transcribe Get info` should include:

- Plugin version.
- Engine version or commit.
- ggml version or commit.
- Supported models.
- Compiled backends.
- Supported audio formats.
- Platform and architecture.

The log must not expose sensitive user data.

---

# 12. Platform-specific implementation

## 12.1 macOS

Target:

- Apple Silicon: arm64.
- Intel: x86_64.

Output:

A Universal 4D plugin bundle.

### Build architecture

Build the two architectures separately where required by ggml's architecture-specific configuration.

Do not assume that a single universal CMake configuration produces correct architecture-specific SIMD and backend settings.

The recommended process is:

1. Configure arm64.
2. Build ggml and Parakeet.
3. Configure x86_64.
4. Build ggml and Parakeet.
5. Merge static libraries for each architecture.
6. Merge architecture slices using `lipo`.
7. Link the final plugin bundle.

### arm64

Enable:

- ggml CPU.
- ARM NEON.
- Supported ARM dot-product optimizations.
- ggml Metal.
- Accelerate where supported.

Metal should be the preferred GPU backend.

Embed the Metal shader library where supported:

`GGML_METAL_EMBED_LIBRARY=ON`

Do not distribute an external Metal shader file unless the selected build configuration requires it.

### x86_64

Enable:

- ggml CPU.
- AVX2.
- FMA.
- F16C.
- Accelerate where supported.

Disable Metal for the Intel slice in version 1 unless it is separately qualified.

Do not enable an AVX2 baseline without documenting its hardware requirements.

If the chosen CPU baseline requires AVX2, perform a CPU feature check before loading the model and return a clear error on unsupported hardware.

### Core ML

Do not include Core ML sidecars in version 1.

The feature adds additional model artifacts and runtime behavior that should be qualified independently.

Reconsider it only after CPU and Metal implementations are stable.

### macOS frameworks

Link only the necessary system frameworks, such as:

- Accelerate
- Metal
- Foundation
- CoreFoundation

Add AudioToolbox only if the optional macOS audio-format support is implemented.

Verify all dependencies with `otool -L`.

## 12.2 Windows

Target:

- Windows x64.
- MSVC.
- Visual Studio 2022 or the version required by the pinned template.

Output:

A native `.4DX` plugin.

### Backend

Version 1 must support CPU inference.

Do not include CUDA or Vulkan in the initial Windows build.

The goal is to produce a self-contained plugin without GPU-specific runtime DLL dependencies.

### Compiler

Use MSVC.

Avoid MinGW.

The upstream speech repository documents a potential MinGW threading-related failure in the mel FFT path.

Use the static MSVC runtime:

`/MT`

Do not use:

`/MD`

The final `.4DX` must not require the Visual C++ Redistributable.

### CPU configuration

Use a documented x64 CPU baseline.

If AVX2, FMA and F16C are required, detect CPU support before model initialization.

Return a clear diagnostic error rather than allowing an illegal-instruction crash.

### Dependency verification

Inspect the final PE imports using `dumpbin /dependents` or the template's package validation.

Reject unintended dependencies such as:

- VCRUNTIME DLLs.
- MSVCP DLLs.
- VCOMP DLLs.
- Third-party runtime DLLs.

---

# 13. Static linking and dependency policy

The objective is to deliver one self-contained native plugin binary per platform, excluding operating-system libraries and frameworks.

## 13.1 Dependencies

Expected components:

| Component | Purpose | Linking |
|---|---|---|
| 4D Plugin SDK | 4D integration | Compiled into plugin |
| qvac-fabric-speech.cpp | Parakeet engine | Static |
| qvac-fabric-llm.cpp ggml tree | Inference backend | Static |
| miniaudio | Audio decoding | Static |
| Apple frameworks | Platform integration | System dynamic |
| Metal | Apple GPU acceleration | System dynamic |

Only include the Parakeet engine and its necessary dependencies.

Do not build the entire upstream speech repository.

Disable unused engines and functionality, including:

- Whisper.
- TTS.
- Audio generation.
- Unrelated inference backends.

## 13.2 CMake

Use CMake for the complete native build.

Set:

```cmake
BUILD_SHARED_LIBS=OFF
```

Use position-independent code where required:

```cmake
CMAKE_POSITION_INDEPENDENT_CODE=ON
```

On Windows:

```cmake
CMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
```

Disable OpenMP unless a concrete, tested requirement justifies it.

Use ggml's internal threading implementation.

Disable unnecessary backend dynamic loading.

Verify the actual option names against the pinned upstream CMake files. Do not copy configuration flags from a different revision without checking them.

## 13.3 Dependency pinning

Do not build against floating `master` branches.

Pin:

- 4D plugin template.
- 4D Plugin SDK.
- qvac-fabric-speech.cpp.
- qvac-fabric-llm.cpp.
- miniaudio.

The following speech and ggml revisions are proposed starting points from the reviewed research:

| Repository | Proposed revision |
|---|---|
| qvac-fabric-speech.cpp | `931b63be72e8` |
| qvac-fabric-llm.cpp | `3cefcca81071` |

These revisions must be checked for availability, compatibility and licensing before adoption.

If either revision must change, document the reason and rerun the complete compatibility suite.

## 13.4 Binary inspection

macOS:

```bash
otool -L transcribe.bundle/Contents/MacOS/transcribe
```

Windows:

```powershell
dumpbin /dependents transcribe.4DX
```

Verify that no unintended third-party shared libraries remain.

Also verify exported symbols.

The plugin should export only the required 4D entry point, `FourDPackex`, where the template and platform require that export arrangement.

Prevent symbol collisions with other plugins that may use their own copies of ggml.

---

# 14. Repository structure

Create the repository using the canonical current branch of:

https://github.com/miyako/4d-plugin-template

Do not copy an old example branch as the authoritative release pipeline.

Follow the template's installed `SKILL.md`, development instructions and pipeline-generation documentation.

Proposed repository:

```text
4d-plugin-transcribepsy2/
│
├── AGENTS.md
├── VERSION
├── README.md
├── README.ja.md
├── THIRD-PARTY-NOTICES/
│   ├── ggml.txt
│   ├── miniaudio.txt
│   └── qvac-parakeet.txt
│
├── .gitmodules
│
├── .github/
│   ├── plugin-pipeline.json
│   └── workflows/
│
├── 4D-Plugin-SDK/
│
├── 4d-plugin-template/
│
├── speech-src/
│
├── fabric-ggml-src/
│
├── miniaudio-src/
│
├── transcribe/
│   ├── CMakeLists.txt
│   ├── Info.plist.in
│   ├── manifest.json
│   ├── constants.xlf
│   │
│   ├── transcribe-4dplugin.cpp
│   ├── transcribe-4dplugin.h
│   │
│   ├── models.cpp
│   ├── models.h
│   │
│   ├── audio.cpp
│   ├── audio.h
│   ├── audio_mac.mm
│   │
│   ├── psy_engine.cpp
│   ├── psy_engine.h
│   │
│   ├── json-helpers.h
│   │
│   └── transcribe-test/
│       └── Project/
│           └── transcribe.4DProject
│
├── docs/
│   ├── ARCHITECTURE.md
│   ├── COMMANDS.md
│   ├── BUILD.md
│   ├── AUDIO.md
│   ├── MODELS.md
│   ├── TESTING.md
│   └── RELEASE.md
│
└── tests/
    ├── fixtures/
    └── native/
```

The precise directory layout may be adjusted to match the template's required conventions.

Do not create duplicate configuration files where the template already defines a canonical location.

Generated workflow files must be maintained through the template generator, not manually edited.

---

# 15. Build and release pipeline

The build and release process must follow the official template.

Use its generated workflow system.

The pipeline must distinguish between:

- Build and Test.
- Bump version.
- Build and Release.

## 15.1 Build and Test

Run on every push and pull request.

Tasks:

1. Checkout pinned submodules.
2. Configure the build.
3. Build Windows x64.
4. Build macOS arm64.
5. Build macOS x86_64.
6. Assemble the universal macOS plugin.
7. Run native tests.
8. Run 4D tests using tool4d.
9. Verify binary dependencies.
10. Validate output layout.

Test builds may use development signing or ad-hoc signing where necessary.

They must never be published as production releases.

## 15.2 Bump version

Use the template's Bump version workflow.

`VERSION` must be the only source of truth for the plugin version.

Do not manually create release tags.

## 15.3 Build and Release

The release workflow must:

1. Select an immutable source commit.
2. Run the complete test pipeline.
3. Build the final binaries.
4. Assemble the distribution package.
5. Sign Windows and macOS binaries.
6. Notarize macOS distribution artifacts.
7. Verify signatures.
8. Validate final package contents.
9. Run installation or loading smoke tests.
10. Publish the release only if all gates pass.

The published version must correspond exactly to the tested source commit.

---

# 16. Code signing and notarization

Signed production binaries are mandatory.

## 16.1 macOS

Use a Developer ID Application certificate.

Requirements:

- Sign the final bundle.
- Use hardened runtime.
- Include a secure timestamp.
- Use minimal entitlements.
- Notarize the ZIP and DMG distribution artifacts.
- Staple the notarization ticket to the DMG.
- Verify the signature and Gatekeeper acceptance.

Example signing command:

```bash
codesign \
  --force \
  --options runtime \
  --timestamp \
  --sign "Developer ID Application" \
  transcribe.bundle
```

The exact command must follow the template's signing procedure.

Do not add JIT or unsigned executable memory entitlements unless a demonstrated technical requirement makes them unavoidable.

Metal with an embedded shader library should not automatically be assumed to require additional entitlements.

## 16.2 Windows

Use Authenticode signing through the template's approved Microsoft Artifact Signing workflow.

Requirements:

- SHA-256 signature.
- RFC 3161 timestamp.
- Valid certificate chain.
- Appropriate code-signing EKU.
- Verification of the final `.4DX`.

Example:

```powershell
signtool verify /pa /v transcribe.4DX
```

Use the template's centralized signing workflow.

Do not introduce independent signing credentials or secrets unnecessarily.

Confirm that the plugin repository and release workflow are enrolled in the central signing policy before attempting production publication.

## 16.3 Signing validation

The release must fail if:

- A signature is invalid.
- A required timestamp is missing.
- A notarization request is rejected.
- A required distribution artifact cannot be verified.
- The final package contains unexpected files.
- The signed binary differs from the tested binary beyond the permitted signing transformation.

---

# 17. Licensing and third-party notices

Before distribution, verify the exact licenses of:

- qvac-fabric-speech.cpp.
- qvac-fabric-llm.cpp / ggml.
- miniaudio.
- TranscribePsy2 model weights.
- Relevant upstream components.

The reviewed proposals identify Apache-2.0, MIT, MIT-0 and Unlicense terms across the relevant components.

Do not assume that the license of the model is identical to the license of every engine dependency.

Check the exact pinned revisions and their `LICENSE` and `NOTICE` files.

Include the appropriate third-party notices in the repository and distribution.

Models are external data files and must not be represented as part of the plugin binary.

Document the model licenses separately.

---

# 18. Testing strategy

Testing is a release requirement, not an optional final step.

The developer must create automated native tests and a dedicated 4D test project.

## 18.1 Native unit tests

Test:

- UTF-8 and UTF-16 conversion.
- 4D parameter conversion.
- Option validation.
- Model handle allocation.
- Model handle lookup.
- Model handle invalidation.
- Concurrent handle operations.
- Cancellation.
- Safe unloading.
- Audio decoding.
- Audio resampling.
- Channel downmixing.
- Audio trimming.
- Empty audio.
- Corrupt audio.
- Invalid PCM geometry.
- Error mapping.

## 18.2 Model integration tests

At minimum:

- 250M Q4_0 model.
- 250M Q8_0 model.
- 0.6B Q4_0 model.
- 0.6B Q8_0 model.

Verify that the engine correctly identifies each model.

The automated CI suite may use a smaller model to reduce download and execution costs, but the complete model matrix must be qualified before release.

## 18.3 Language tests

Test representative languages from both model families.

Minimum test languages:

- English.
- German.
- French.
- Spanish.
- Italian.
- Dutch.
- Polish.
- Portuguese.

Also test representative languages exclusive to the 0.6B model.

Use reference audio and compare transcripts against the upstream CLI using the same model and engine revision.

Do not require exact equality against a human transcript in cases where multiple valid transcription outputs are possible.

## 18.4 Audio tests

Test:

- 16 kHz mono WAV.
- 44.1 kHz stereo WAV.
- 48 kHz stereo WAV.
- Supported FLAC.
- Supported MP3.
- PCM Float32.
- PCM Int16.
- Silent recordings.
- Corrupt WAV.
- Truncated audio.
- Very short recordings.
- Long recordings.
- Invalid sample rates.
- Invalid channel counts.
- Invalid BLOB lengths.

## 18.5 Long-form tests

Test recordings of:

- Approximately 70 seconds.
- 10 minutes.
- 30 minutes.
- 60 minutes.

Verify:

- Long-form windowing.
- Overlap handling.
- No missing transcript sections.
- No duplicated transcript sections.
- Bounded memory usage.
- Cancellation during long inference.

Use the model's recommended default windowing unless testing demonstrates a reason to override it.

The previously researched 60-second window and 25% overlap are useful test configurations, but they must not be hardcoded as universal model requirements without checking the actual API and model recommendations.

## 18.6 Platform tests

Test on actual hardware:

| Platform | Required qualification |
|---|---|
| macOS Apple Silicon | Native arm64 4D host |
| macOS Intel | Native x86_64 4D host |
| Windows | Native x64 4D host |

Verify both CPU and Metal where applicable.

Rosetta execution is not a substitute for native Intel testing.

## 18.7 Concurrency tests

Test:

1. Two independent model handles.
2. Two processes accessing the same model.
3. Concurrent model creation.
4. Cancellation from a second process.
5. Unloading while transcription is active.
6. Plugin shutdown during active work.
7. Multiple sequential transcriptions.
8. Invalid handles after unloading.

No test may produce a crash, deadlock, memory corruption or use-after-free.

## 18.8 Real 4D host tests

tool4d testing alone is insufficient for all threading and host integration requirements.

Use a real 4D host to validate:

- Plugin loading.
- Command registration.
- Model loading.
- Audio transcription.
- Preemptive execution.
- Worker process behavior.
- Cancellation.
- Application shutdown.
- Signed plugin installation.

Verify that a deliberately failing test assertion is detected by the test pipeline.

---

# 19. Implementation milestones

Work in stages.

Do not start with the complete feature set before proving the inference engine integration.

## M1 — Technical feasibility spike

Objective: prove that the native engine can run the actual TranscribePsy2 models inside a minimal 4D plugin.

Tasks:

1. Clone and pin the upstream repositories.
2. Inspect the exact Parakeet public API.
3. Build Parakeet only.
4. Build ggml statically.
5. Implement a minimal 4D plugin.
6. Load the 250M Q4_0 GGUF.
7. Transcribe a short WAV.
8. Compare the output with the upstream CLI.
9. Repeat on Windows.
10. Repeat on macOS arm64.
11. Verify the macOS x86_64 slice.

Deliverables:

- Working minimal plugin.
- Build instructions.
- Exact dependency revisions.
- API compatibility report.
- Initial performance measurements.

**Acceptance:** Successful transcription using the real C++ API from a real 4D host on both operating systems.

Do not proceed to full integration until this milestone passes.

## M2 — Core plugin API

Implement:

- Model handle registry.
- Model loading.
- Model unloading.
- Model information.
- File transcription.
- Result objects.
- Error handling.
- Logging.

**Acceptance:** All core commands work through 4D.

## M3 — Audio processing

Implement:

- WAV decoding.
- FLAC decoding.
- MP3 decoding.
- Encoded BLOB input.
- PCM BLOB input.
- Channel conversion.
- Resampling.
- Trimming.
- Long-form support.

**Acceptance:** All advertised audio formats work consistently on both platforms.

## M4 — Threading and control

Implement:

- Native worker execution.
- Progress reporting.
- Cancellation.
- Safe model unloading.
- Shutdown handling.
- Memory preflight.

**Acceptance:** Concurrency and cancellation tests pass without crashes or resource leaks.

## M5 — Platform optimization

Implement and qualify:

- CPU optimizations.
- Metal on Apple Silicon.
- Universal macOS build.
- Windows x64 static build.
- Binary dependency verification.

**Acceptance:** All platform qualification tests pass.

## M6 — Production release

Implement:

- Final repository configuration.
- Generated CI pipeline.
- Third-party notices.
- Windows signing.
- macOS signing.
- Notarization.
- Release verification.
- Documentation.

**Acceptance:** A clean, signed and verified 1.0.0 distribution package is published.

---

# 20. Documentation deliverables

The developer must provide the following documentation.

## README.md

Include:

- Project overview.
- Supported platforms.
- Supported models.
- Installation.
- Model acquisition.
- Basic usage.
- Supported audio formats.
- Limitations.
- License information.

## README.ja.md

Provide a Japanese version of the user-facing documentation.

## COMMANDS.md

Document every 4D command with:

- Syntax.
- Parameter types.
- Options.
- Return values.
- Error codes.
- Examples.

## MODELS.md

Document:

- Model variants.
- Supported languages.
- Quantizations.
- Model downloads.
- SHA-256 verification.
- Model memory considerations.
- Model licensing.

## AUDIO.md

Document:

- Supported formats.
- Sample rates.
- PCM formats.
- Resampling.
- Channel handling.
- Audio limitations.

## BUILD.md

Document:

- Required development tools.
- Submodules.
- CMake configuration.
- Windows build.
- macOS arm64 build.
- macOS x86_64 build.
- Universal binary assembly.
- Dependency verification.

## TESTING.md

Document:

- Native tests.
- 4D integration tests.
- Model tests.
- Platform qualification.
- Concurrency tests.
- Performance tests.

## RELEASE.md

Document:

- Version management.
- Signing.
- Notarization.
- Artifact verification.
- Release workflow.

---

# 21. Performance and quality requirements

The primary requirement is correct transcription, stable operation and predictable memory use.

Performance optimization must not compromise transcription quality.

Measure:

- Model load time.
- First transcription latency.
- Subsequent transcription latency.
- Audio preprocessing time.
- Encoder time.
- Decoder time.
- Total inference time.
- Peak resident memory.
- CPU utilization.
- Metal utilization where available.

Calculate real-time factor:

`RTF = transcription processing time / audio duration`

An RTF below 1.0 indicates faster-than-real-time processing.

Publish actual measurements for each tested model and platform.

Do not invent performance targets before establishing baseline measurements.

---

# 22. Important engineering rules

The following requirements are mandatory.

1. Use the actual public Parakeet C++ API.
2. Do not shell out to external executables.
3. Do not require Python or PyTorch at runtime.
4. Do not embed model weights in the plugin.
5. Pin all upstream dependencies.
6. Build only the required inference components.
7. Prefer static linking.
8. Use `/MT` on Windows.
9. Produce a genuine macOS Universal binary.
10. Use CPU on Windows in version 1.
11. Use CPU and qualified Metal support on macOS.
12. Never destroy an engine while inference is running.
13. Never call 4D SDK functions from an inference worker.
14. Never allow C++ exceptions to cross the plugin boundary.
15. Validate every external parameter.
16. Do not fabricate timestamps or model metadata.
17. Do not claim support for untested audio formats.
18. Do not enable `threadSafe: true` without an audit.
19. Do not publish unsigned production binaries.
20. Do not bypass the official plugin-template release process.

---

# 23. Outstanding technical questions

These items must be resolved during implementation rather than guessed.

| Question | Required action |
|---|---|
| Exact TranscribePsy2 API compatibility | Verify both GGUF models with pinned Parakeet |
| Exact C++ option names | Inspect pinned headers |
| Segment and timestamp availability | Verify actual TDT result structures |
| Language forcing | Verify whether language hints are supported |
| Long-form defaults | Inspect model-specific engine defaults |
| Resampler quality | Measure transcription quality |
| Thread safety | Audit ggml and Parakeet global state |
| Metal behavior | Test on real Apple Silicon hardware |
| Intel CPU baseline | Verify minimum supported instruction set |
| Audio decoder coverage | Test every advertised format |
| Signing enrollment | Verify central Windows signing policy |
| macOS deployment target | Verify compatibility with the selected 4D version |

Any unresolved item that affects the advertised functionality must be closed before release.

---

# 24. Final acceptance criteria

Version 1.0.0 is complete only when all of the following are true.

## Functional

- [ ] The plugin loads in 4D on Windows x64.
- [ ] The plugin loads in 4D on macOS arm64.
- [ ] The plugin loads in 4D on macOS x86_64.
- [ ] Both TranscribePsy2 models load.
- [ ] Supported quantizations load.
- [ ] File transcription works.
- [ ] Encoded BLOB transcription works.
- [ ] Raw PCM transcription works.
- [ ] Audio resampling works.
- [ ] Long-form transcription works.
- [ ] Model unloading works.
- [ ] Cancellation works.
- [ ] Error handling works.
- [ ] Model information works.
- [ ] Memory preflight works.
- [ ] Diagnostics work.

## Technical

- [ ] No command-line subprocess is required.
- [ ] No Python runtime is required.
- [ ] No PyTorch runtime is required.
- [ ] Third-party dependencies are statically linked where required.
- [ ] Windows uses the static CRT.
- [ ] macOS binary is Universal.
- [ ] Metal works on qualified Apple Silicon systems.
- [ ] No unintended dynamic libraries remain.
- [ ] All upstream dependencies are pinned.
- [ ] Third-party notices are complete.

## Stability

- [ ] No unhandled C++ exceptions.
- [ ] No engine destruction during inference.
- [ ] No use-after-free.
- [ ] No deadlocks in cancellation or unloading.
- [ ] Concurrency tests pass.
- [ ] Long recordings do not cause uncontrolled memory growth.
- [ ] Plugin shutdown is safe.

## Distribution

- [ ] CI passes on both operating systems.
- [ ] 4D integration tests pass.
- [ ] Windows Authenticode signature is valid.
- [ ] macOS Developer ID signature is valid.
- [ ] macOS notarization is accepted.
- [ ] Gatekeeper verification succeeds.
- [ ] Final package contains the expected files only.
- [ ] Version and source commit are traceable.
- [ ] README and technical documentation are complete.

---

# 25. Developer's first assignment

Before implementing the complete plugin, start with a technical feasibility report.

The report must contain:

1. The exact upstream commit of `qvac-fabric-speech.cpp`.
2. The exact upstream ggml commit.
3. The actual Parakeet public API declarations used.
4. The CMake configuration required to build Parakeet only.
5. Confirmation that both TranscribePsy2 models load.
6. A successful CPU transcription test.
7. A successful Apple Silicon Metal transcription test.
8. A successful Windows x64 transcription test.
9. A successful Intel macOS test.
10. The resulting binary dependency reports.
11. A preliminary memory and performance report.
12. Any upstream modifications needed.

The first objective is to prove that TranscribePsy2 works through the native C++ API inside a 4D plugin on both operating systems.

Once this has been demonstrated, proceed with the full command interface, audio processing, threading, testing and release implementation.

---

# Final implementation direction

Build a small, focused, native 4D plugin around the Parakeet engine.

Do not turn this into a general-purpose speech framework or a wrapper around the upstream command-line application.

The plugin should provide a straightforward 4D programming interface while keeping model execution, audio processing, memory management and platform-specific implementation entirely native.

The most important priorities are:

1. Correct model compatibility.
2. Reliable native integration with 4D.
3. Safe threading and lifecycle management.
4. Consistent Windows and macOS behavior.
5. Minimal external dependencies.
6. Reproducible builds and signed distribution.

The developer should follow the official `miyako/4d-plugin-template` as the authoritative reference for all 4D plugin conventions and release engineering decisions.

This specification defines the intended product and acceptance requirements. Where an upstream API or template detail differs from an illustrative example here, the pinned upstream source and official SDK take precedence, and the implementation must document the resulting adjustment.