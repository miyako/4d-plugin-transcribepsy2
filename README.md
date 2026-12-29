# TranscribePsy2 4D plugin

English | [日本語](README.ja.md)

Offline speech-to-text inside 4D, using the
[TranscribePsy2](https://huggingface.co/blog/qvac/transcribepsy2) models on the
Parakeet engine of [qvac-fabric-speech.cpp](https://github.com/tetherto/qvac-fabric-speech.cpp).

| Platform | Backends |
|---|---|
| macOS 13.3+, Apple Silicon | Metal, CPU |
| macOS 13.3+, Intel | CPU (needs AVX2, FMA, F16C, BMI2) |
| Windows x64 | CPU (needs AVX2, FMA, F16C, BMI2) |

## Install

Download `transcribe-<version>.zip` (macOS and Windows) or `.dmg` (macOS) from
[Releases](https://github.com/miyako/4d-plugin-transcribepsy2/releases) and copy
`transcribe.bundle` into your project's `Plugins` folder.

## Get a model

Models are not part of the plugin. Download one `.gguf` file:
[0.6B, 25 languages](https://huggingface.co/qvac/TranscribePsy2-0.6B-ggufs) or
[250M, 8 languages](https://huggingface.co/qvac/TranscribePsy2-250M-EU-sub-ggufs).
See [docs/MODELS.md](docs/MODELS.md).

## Use

```4d
var $model : Integer
var $result : Object

$model:=Transcribe Load model(File("/RESOURCES/model.gguf").platformPath)
If ($model>0)
	$result:=Transcribe File($model; File("/RESOURCES/speech.wav").platformPath)
	If ($result.success)
		ALERT($result.text)
	Else
		ALERT($result.error.message)
	End if
	Transcribe UNLOAD MODEL($model)
Else
	ALERT(JSON Stringify(Transcribe Get log))
End if
```

Audio: WAV, FLAC, MP3 and raw PCM. Long recordings are processed in windows.
All commands are in [docs/COMMANDS.md](docs/COMMANDS.md).

## Limitations

- Batch transcription only: no live microphone or streaming input.
- No speaker labels, no word-level timestamps, no translation, no Japanese.
- Commands are not thread-safe for 4D preemptive processes. Run long jobs in a
  cooperative worker; the commands yield while working.

## Licences

The plugin is [MIT](LICENSE). Linked libraries are listed in
[THIRD-PARTY-NOTICES](THIRD-PARTY-NOTICES). The model weights have their own
terms: see each model card.

Building, testing and releasing: [docs/BUILD.md](docs/BUILD.md).
