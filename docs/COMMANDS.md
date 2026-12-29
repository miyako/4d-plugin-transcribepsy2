# Commands

Paths are platform paths (`File(...).platformPath`); POSIX paths also work on macOS.
Unknown option properties are ignored. A known property with a wrong type or an
out-of-range value is an error.

## Transcribe Load model ( path {; options} ) : Integer

Returns a handle, or `0`; the reason is in `Transcribe Get log`.

| Option | Default | Meaning |
|---|---|---|
| `threads` | 0 | CPU threads; 0 lets the engine choose |
| `backend` | `"auto"` | `"auto"`, `"cpu"` or `"metal"` (Apple Silicon only) |
| `gpu` | True | False keeps `"auto"` on the CPU |
| `prewarm`, `prewarmSeconds` | False, 1 | Pay first-run setup cost at load time |
| `verbose` | False | More engine logging |
| `longFormWindowSeconds` | 0 | Encoder window; 0 uses the model's own default |
| `longFormOverlap` | 0 | Fraction of the window shared with neighbours (0–0.9) |

## Transcribe UNLOAD MODEL ( model )

Cancels work on the model, waits for it to end, then frees it. Unknown handles are ignored.

## Transcribe Get model info ( model ) : Object

`success`, `loaded`, `modelPath`, `modelType`, `backend` (`cpu`/`metal`), `device`, `threads`.

## Transcribe Check model ( path {; options} ) : Object

Estimates memory without loading the weights: `success`, `fits`, `modelType`,
`device`, `requiredBytes`, `weightsBytes`, `encoderComputeBytes`, `hostBytes`,
`report`. Options: `audioSeconds` (300), `marginBytes` (268435456), `threads`,
`backend`, `gpu`, `longFormWindowSeconds`, `longFormOverlap`.

## Transcribe File ( model ; path {; options} ) : Object
## Transcribe Data ( model ; blob {; options} ) : Object
## Transcribe PCM ( model ; blob {; options} ) : Object

`File` reads WAV, FLAC or MP3; `Data` takes the same formats in a BLOB; `PCM`
takes raw interleaved little-endian samples.

| Option | Default | Meaning |
|---|---|---|
| `segments` | False | Return timed segments |
| `segmentSeconds` | 1.0 | Approximate segment length (0.1–60) |
| `startSeconds` | 0 | Skip this much audio |
| `durationSeconds` | 0 | Length to transcribe; 0 means to the end |
| `channel` | `"mix"` | `"mix"` or a channel number, starting at 1 |
| `onProgress` | "" | Project method to call while working |
| `progressInterval` | 250 | Milliseconds between calls |
| `sampleRate` | — | **PCM only, required** |
| `channels` | 1 | PCM only |
| `sampleFormat` | `"f32"` | PCM only: `"f32"` or `"s16"` |

A successful result:

```json
{
  "success": true, "cancelled": false, "text": "…",
  "segments": [{"text": "…", "start": 0.0, "end": 1.2, "startsWord": true}],
  "audio": {"format": "wav", "sourceSampleRate": 44100, "sourceChannels": 2, "durationSeconds": 2.4},
  "timing": {"audioDecodeMs": 0, "preprocessMs": 0, "encoderMs": 0, "decoderMs": 0, "totalMs": 0, "realTimeFactor": 0},
  "backend": "CPU", "encoderFrames": 30
}
```

Segment times are seconds from the start of the recording. A segment with
`startsWord` False continues the previous segment's last word.

A failure has `success` False and `error.code`, `error.message`. Partial text is
never returned for a cancelled job. Recordings are limited to 4 hours.

### Progress method

```4d
#DECLARE($event : Object)->$abort : Boolean
// $event.model, $event.phase ("decode", "preprocess", "transcribe"),
// $event.processedSeconds, $event.totalSeconds
$abort:=False
```

`processedSeconds` advances during transcription only when `segments` is True.

## Transcribe ABORT ( model )

Cancels the jobs running on a model; call it from another process.

## Transcribe Get info : Object

`version`, `engine`, `engineCommit`, `ggmlCommit`, `supportedModels`, `backends`,
`audioFormats`, `platform`, `architecture`, `processorSupported`.

## Transcribe Get log : Collection

Up to 1000 entries of `time` (Unix milliseconds), `level`, `message`. Model paths
are logged; audio and transcripts are not.

## Error constants

| Constant | Value |
|---|---:|
| `Transcribe no error` | 0 |
| `Transcribe invalid handle` | -1 |
| `Transcribe model load failed` | -2 |
| `Transcribe unsupported audio` | -3 |
| `Transcribe audio decode failed` | -4 |
| `Transcribe invalid option` | -5 |
| `Transcribe busy` | -6 |
| `Transcribe cancelled` | -7 |
| `Transcribe engine error` | -8 |
| `Transcribe out of memory` | -9 |

String constants: `Transcribe backend auto`, `... cpu`, `... metal`,
`Transcribe format f32`, `Transcribe format s16`.
