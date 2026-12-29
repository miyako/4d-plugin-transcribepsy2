# TranscribePsy2 4D プラグイン

[English](README.md) | 日本語

[TranscribePsy2](https://huggingface.co/blog/qvac/transcribepsy2) モデルと
[qvac-fabric-speech.cpp](https://github.com/tetherto/qvac-fabric-speech.cpp) の
Parakeet エンジンによる、4D 上のオフライン音声認識プラグインです。

| プラットフォーム | バックエンド |
|---|---|
| macOS 13.3 以降（Apple シリコン） | Metal、CPU |
| macOS 13.3 以降（Intel） | CPU（AVX2・FMA・F16C・BMI2 が必要） |
| Windows x64 | CPU（AVX2・FMA・F16C・BMI2 が必要） |

## インストール

[Releases](https://github.com/miyako/4d-plugin-transcribepsy2/releases) から
`transcribe-<version>.zip`（macOS・Windows）または `.dmg`（macOS）をダウンロードし、
`transcribe.bundle` をプロジェクトの `Plugins` フォルダーにコピーします。

## モデルの入手

モデルはプラグインに含まれません。`.gguf` ファイルを1つダウンロードしてください。
[0.6B（25言語）](https://huggingface.co/qvac/TranscribePsy2-0.6B-ggufs) または
[250M（8言語）](https://huggingface.co/qvac/TranscribePsy2-250M-EU-sub-ggufs)。
詳細は [docs/MODELS.md](docs/MODELS.md) を参照してください。

## 使い方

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

対応する音声は WAV、FLAC、MP3 と生の PCM です。長い録音は区間に分けて処理します。
全コマンドは [docs/COMMANDS.md](docs/COMMANDS.md)（英語）を参照してください。

## 制限事項

- 一括の文字起こしのみです。マイク入力やストリーミングには対応していません。
- 話者ラベル、単語単位のタイムスタンプ、翻訳、日本語認識はありません。
- コマンドはプリエンプティブプロセスでは使えません。長い処理は協調型のワーカーで
  実行してください（処理中、コマンドは他のプロセスに実行を譲ります）。

## ライセンス

プラグインは [MIT](LICENSE) です。リンクしているライブラリは
[THIRD-PARTY-NOTICES](THIRD-PARTY-NOTICES) を参照してください。モデルの重みには
それぞれ独自の条件があります（各モデルカードを参照）。

ビルド・テスト・リリースの手順: [docs/BUILD.md](docs/BUILD.md)
