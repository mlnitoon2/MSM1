# Building MSM1

## Layout

- `include/game/`, `src/`: native reconstruction.
- `src/android/`: JNI lifecycle bridge.
- `android/`: Gradle packaging and Android activity.
- `tools/`: asset staging, build, format and APK verification.
- `tests/`: native and asset regression tests.
- `assets.zip`: supplied original game data.

## Android

Install JDK 17 and Gradle 8.9. Set ANDROID_HOME to your SDK directory. Install packages:

```sh
sdkmanager "platforms;android-35" "build-tools;35.0.0" "ndk;28.2.13676358" "cmake;3.22.1"
python tools/build_android.py --hydra ../HydraLegacy
```

On Windows use PowerShell with Python, Gradle and sdkmanager on PATH. The build script uses the SDK's Windows CMake and Ninja executables automatically.

GitHub Actions checks out HydraLegacy with the repository's HYDRA_TOKEN secret, using read-only access and a pinned engine commit. Formatting is committed before the host and APK jobs. Successful main-branch builds upload the verified ARM64 APK as an Actions artifact and commit it as `MSM1.apk` in the repository root. APK-only commits do not trigger another build, and publication refuses stale source revisions. The published APK uses the persistent key documented in [SIGNING.md](SIGNING.md); unsigned-by-persistent-key test artifacts are not published. If checkout fails with HTTP 403 or 404, update HYDRA_TOKEN to grant Contents: Read on the private HydraLegacy repository (not just MSM1).

## Host tests

```sh
python tools/test_stage_assets.py
python tools/stage_apk_assets.py assets.zip build/android-stage/assets
cmake -S . -B build/host -DMSM_USE_HYDRA=OFF
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

For the native startup test, configure with MSM_USE_HYDRA=ON and build the msm_startup_tests target. The test needs staged original assets.

The app uses a separate Android application ID (com.bigbluebubble.singingmonsters.v1) to avoid replacing the official app. The original IPA is landscape; Android supports both landscape directions. The startup art is presented by Android, not the recovered Hydra renderer; the world is rendered through native GLES2; original menu and gameplay parity remain in progress.
