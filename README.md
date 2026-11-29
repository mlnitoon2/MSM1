# My Singing Monsters 1.0.2

Native source reconstruction of the early iOS version of My Singing Monsters using HydraLegacy.

## Status

The native startup path decodes the original resource manifests, preloads the six game textures and decodes Rev 1 AE animation resources and their sprite-sheet dependencies. Android presents the loading artwork, progress mask and original loading music. It does not yet implement the full original login, loading sequence, islands, monster behavior, MIDI playback or multiplayer.

## Local authentication

The APK starts an embedded loopback authentication server automatically. No PC server is required. See [authentication format](server/README.md). After local anonymous authentication, an embedded native SFS2X wire service loads a persistent local Plant Island, with an SFS library requests, original island tiles, camera controls and MIDI-triggered sample playback. The original market templates, nursery, egg purchase, incubation, hatch/place, feed, collect, mute and sell are connected to local SFS state. Local balancing and IDs are explicitly provisional; this is not the complete original server. See [SFS notes](server/SFS.md).

## Build

The Android GitHub Actions workflow builds an ARM64 APK using NDK r28 and uploads it as the **MSM1-APK** artifact. Successful main-branch builds automatically commit the verified APK to the repository root as [MSM1.apk](MSM1.apk). See [Actions](../../actions) and [build instructions](docs/BUILDING.md).

For local builds, place HydraLegacy next to MSM1, install Android SDK 35, NDK 28.2.13676358, CMake 3.22.1, JDK 17 and Gradle 8.9, then run:

```sh
python tools/build_android.py
```

The output is `out/MSM1.apk`. Run `python tools/format.py` to format C++ and Java sources.

The checked-in `assets.zip` contains the game data. The build extracts and verifies the asset inventory without changing the source archive.

## Android updates

The Android app is labeled **My Singing Monsters**, with the application ID `com.bigbluebubble.singingmonsters.v1`. Configure the persistent private signing key once using [signing instructions](docs/SIGNING.md). Without the key, CI produces a test artifact but deliberately does not publish a randomly signed replacement APK.
