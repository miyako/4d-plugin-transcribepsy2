# Build, test, release

## Sources

```sh
git clone --recurse-submodules https://github.com/miyako/4d-plugin-transcribepsy2
```

| Submodule | Pinned at |
|---|---|
| `speech-src` (qvac-fabric-speech.cpp) | `931b63be72e8` |
| `fabric-ggml-src` (qvac-fabric-llm.cpp, `ggml/` only is built) | `3cefcca81071` |
| `miniaudio-src` | `877ea4a7c260` |
| `4D-Plugin-SDK`, `4d-plugin-template` | see `git submodule status` |

## Build

CMake 3.20+, Xcode or Visual Studio with C++17.

```sh
# macOS: each architecture is built separately, then merged
cmake -S transcribe -B transcribe/build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=13.3
# Windows
cmake -S transcribe -B transcribe/build -A x64

cmake --build transcribe/build --config Release --parallel
ctest --test-dir transcribe/build -C Release --output-on-failure
```

The plugin is written to `transcribe/transcribe-test/Plugins`. The engine and
tests alone also build on Linux from `transcribe/core`.

## Tests

`ctest` downloads the 250M q4_0 model (checksum pinned) and checks audio
handling, errors, inference, two concurrent models, long input, cancellation and
unloading during work. The 4D test project (`test_all`) then loads the plugin in
tool4d; its inference tests run when that downloaded model is present.

## Release

`VERSION` is the only version source.

1. Run **Build** (`release.yml`) from the Actions tab on `main`. It builds, tests,
   signs `transcribe.4DX` with Authenticode through
   [4d-windows-signing](https://github.com/miyako/4d-windows-signing), signs and
   notarises the macOS bundle, ZIP and DMG, then publishes `vVERSION`.
2. For later versions, run **Bump version** first.

Requirements:

- This repository must be listed in `4d-windows-signing`'s
  `policy/signing-policy.json`.
- Secrets for the `release-signing` environment: `APPLE_DEVELOPER_ID_CERTIFICATE`,
  `APPLE_DEVELOPER_ID_CERTIFICATE_PASSWORD`, `KEYCHAIN_PASSWORD`,
  `NOTARYTOOL_APPLE_ID`, `NOTARYTOOL_TEAM_ID`, `NOTARYTOOL_PASSWORD`.

Workflows and `scripts/` are generated from `4d-plugin-template`; do not edit them.

## Not yet qualified

- Real 4D (not tool4d) on any platform, and installation of the released package.
- Intel Macs: the x86_64 slice is compiled but never executed in CI.
- Metal on physical Apple Silicon: CI runners are virtual machines.
- Recordings of 10 minutes and longer, peak memory and speed.
- Preemptive execution (`threadSafe` is false).
