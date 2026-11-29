# My Singing Monsters 1.0.2

Native source reconstruction of the early iOS version of My Singing Monsters using HydraLegacy.

## Status

The initial Android project boots a native Hydra startup harness, validates the original assets and displays the recovered login artwork. It does not yet implement the original login, loading sequence, islands, monster behavior, MIDI playback or multiplayer.

## Build

The Android GitHub Actions workflow builds an ARM64 APK using NDK r28 and uploads it as the **MSM1-APK** artifact. Successful main-branch builds automatically commit the verified APK to the repository root as [MSM1.apk](MSM1.apk). See [Actions](../../actions) and [build instructions](docs/BUILDING.md).

For local builds, place HydraLegacy next to MSM1, install Android SDK 35, NDK 28.2.13676358, CMake 3.22.1, JDK 17 and Gradle 8.9, then run:

```sh
python tools/build_android.py
```

The output is `out/MSM1.apk`. Run `python tools/format.py` to format C++ and Java sources.

The checked-in `assets.zip` contains the game data. The build extracts and verifies the asset inventory without changing the source archive.
