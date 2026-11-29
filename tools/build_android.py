#!/usr/bin/env python3
"""Build the ARM64 library, stage original data, assemble and verify the Android APK."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
NDK = "28.2.13676358"
CMAKE = "3.22.1"


def run(*args, cwd=ROOT):
    subprocess.run([str(arg) for arg in args], cwd=cwd, check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdk", default=os.environ.get("ANDROID_HOME") or os.environ.get("ANDROID_SDK_ROOT"))
    parser.add_argument("--hydra", type=Path, default=ROOT.parent / "HydraLegacy")
    parser.add_argument("--gradle", default="gradle")
    parser.add_argument("--jobs", type=int, default=4)
    args = parser.parse_args()
    if not args.sdk:
        parser.error("Set ANDROID_HOME or pass --sdk")
    sdk = Path(args.sdk).resolve()
    toolchain = sdk / "ndk" / NDK / "build/cmake/android.toolchain.cmake"
    cmake = sdk / "cmake" / CMAKE / "bin" / ("cmake.exe" if os.name == "nt" else "cmake")
    ninja = cmake.with_name("ninja.exe" if os.name == "nt" else "ninja")
    if not cmake.is_file() or not toolchain.is_file():
        parser.error(f"Install Android NDK {NDK} and CMake {CMAKE}")
    gradle = shutil.which(args.gradle)
    if not gradle:
        parser.error("Gradle 8.9 is required; add it to PATH or pass --gradle")
    os.environ["ANDROID_HOME"] = str(sdk)
    os.environ["ANDROID_SDK_ROOT"] = str(sdk)
    build = ROOT / "build/android"
    stage = ROOT / "build/android-stage"
    run(sys.executable, ROOT / "tools/stage_apk_assets.py", ROOT / "assets.zip", stage / "assets")
    configure = [cmake, "-S", ROOT, "-B", build, "-G", "Ninja",
                 f"-DCMAKE_TOOLCHAIN_FILE={toolchain}", "-DANDROID_ABI=arm64-v8a",
                 "-DANDROID_PLATFORM=android-23", "-DANDROID_STL=c++_static",
                 f"-DHYDRA_LEGACY_DIR={args.hydra.resolve()}", "-DMSM_USE_HYDRA=ON",
                 "-DCMAKE_BUILD_TYPE=Release", "-DBUILD_TESTING=OFF"]
    if ninja.is_file():
        configure.append(f"-DCMAKE_MAKE_PROGRAM={ninja}")
    run(*configure)
    run(cmake, "--build", build, "--target", "msm1", "--parallel", args.jobs)
    lib = stage / "jniLibs/arm64-v8a"
    lib.mkdir(parents=True, exist_ok=True)
    shutil.copy2(build / "libmsm1.so", lib / "libmsm1.so")
    run(gradle, "--no-daemon", ":app:assembleDebug", cwd=ROOT / "android")
    output = ROOT / "out/MSM1.apk"
    output.parent.mkdir(exist_ok=True)
    shutil.copy2(ROOT / "android/app/build/outputs/apk/debug/app-debug.apk", output)
    run(sys.executable, ROOT / "tools/verify_apk.py", output, stage / "assets")
    print(output)


if __name__ == "__main__":
    main()
