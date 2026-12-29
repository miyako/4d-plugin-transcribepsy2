# Models

Both repositories are public. Each publishes `SHA256SUMS`: verify your download.

| Model | Languages | Files |
|---|---|---|
| [TranscribePsy2-0.6B](https://huggingface.co/qvac/TranscribePsy2-0.6B-ggufs) | 25 European | `f16`, `q8_0` (recommended), `q5_0`, `q4_0` |
| [TranscribePsy2-250M-EU-sub](https://huggingface.co/qvac/TranscribePsy2-250M-EU-sub-ggufs) | nl, en, fr, de, it, pl, pt, es | `q8_0` (recommended), `q5_0`, `q4_0` |

There is no language option: the model detects the language. Smaller
quantisations use less memory and are less accurate. Use
`Transcribe Check model` to estimate memory before loading. Each handle holds its
own copy of the weights.

The model cards list Apache-2.0 plus upstream terms; read them before
redistributing a model.

## What has been tested

Automated tests run the **250M q4_0** model on one English sample. The other
files, the other languages, the 0.6B model and transcription accuracy have not
been tested by this project.
