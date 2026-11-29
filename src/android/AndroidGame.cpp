#include "game/Game.h"
#include <jni.h>
#include <memory>
#include <stdexcept>

namespace {
    std::unique_ptr<msm::Game> runtime;

    std::string string(JNIEnv* env, jstring value) {
        if (!value)
            throw std::runtime_error("Missing native path");
        const char* bytes = env->GetStringUTFChars(value, nullptr);
        if (!bytes)
            throw std::runtime_error("Cannot read native path");
        std::string result(bytes);
        env->ReleaseStringUTFChars(value, bytes);
        return result;
    }

    void report(JNIEnv* env, const std::exception& e) {
        if (!env->ExceptionCheck())
            env->ThrowNew(env->FindClass("java/lang/IllegalStateException"), e.what());
    }
} // namespace

extern "C" JNIEXPORT void JNICALL Java_com_bigbluebubble_msm1_MSMActivity_nativeStart(
    JNIEnv* env, jclass, jstring assets, jstring saves) {
    try {
        runtime.reset();
        runtime = std::make_unique<msm::Game>(string(env, assets), string(env, saves));
    } catch (const std::exception& e) {
        report(env, e);
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_bigbluebubble_msm1_MSMActivity_nativeResize(JNIEnv* env, jclass, jint width, jint height) {
    try {
        if (runtime)
            runtime->resize(width, height);
    } catch (const std::exception& e) {
        report(env, e);
    }
}

extern "C" JNIEXPORT void JNICALL Java_com_bigbluebubble_msm1_MSMActivity_nativeTick(JNIEnv* env,
                                                                                     jclass,
                                                                                     jfloat dt) {
    try {
        if (runtime)
            runtime->tick(dt);
    } catch (const std::exception& e) {
        report(env, e);
    }
}

extern "C" JNIEXPORT void JNICALL Java_com_bigbluebubble_msm1_MSMActivity_nativePause(JNIEnv*,
                                                                                      jclass) {
    if (runtime)
        runtime->pause();
}

extern "C" JNIEXPORT void JNICALL Java_com_bigbluebubble_msm1_MSMActivity_nativeResume(JNIEnv*,
                                                                                       jclass) {
    if (runtime)
        runtime->resume();
}

extern "C" JNIEXPORT void JNICALL Java_com_bigbluebubble_msm1_MSMActivity_nativeStop(JNIEnv*,
                                                                                     jclass) {
    runtime.reset();
}

extern "C" JNIEXPORT jfloat JNICALL
Java_com_bigbluebubble_msm1_MSMActivity_nativeLoadingProgress(JNIEnv*, jclass) {
    return runtime ? runtime->loadingProgress() : 0.f;
}

extern "C" JNIEXPORT void JNICALL Java_com_bigbluebubble_msm1_MSMActivity_nativeAuthComplete(
    JNIEnv* env, jclass, jstring id, jstring session) {
    try {
        if (!runtime)
            throw std::runtime_error("Game not started");
        runtime->authComplete(string(env, id), string(env, session));
    } catch (const std::exception& e) {
        report(env, e);
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_bigbluebubble_msm1_MSMActivity_nativeRenderIsland(JNIEnv* env, jclass, jintArray target) {
    try {
        if (!runtime || !target)
            throw std::runtime_error("Missing island render target");
        const auto& image = runtime->renderIsland();
        if (env->GetArrayLength(target) != static_cast<jsize>(image.pixels.size()))
            throw std::runtime_error("Wrong island render target size");
        std::vector<jint> pixels;
        pixels.reserve(image.pixels.size());
        for (const auto& c : image.pixels)
            pixels.push_back(static_cast<jint>((uint32_t(c.a) << 24) | (uint32_t(c.r) << 16) |
                                               (uint32_t(c.g) << 8) | uint32_t(c.b)));
        env->SetIntArrayRegion(target, 0, static_cast<jsize>(pixels.size()), pixels.data());
    } catch (const std::exception& e) {
        report(env, e);
    }
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_bigbluebubble_msm1_MSMActivity_nativeCatalog(JNIEnv* env, jclass) {
    try {
        auto text = runtime->world().catalog();
        return env->NewStringUTF(text.c_str());
    } catch (const std::exception& e) {
        report(env, e);
        return nullptr;
    }
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_bigbluebubble_msm1_MSMActivity_nativeTakeAudio(JNIEnv* env, jclass) {
    try {
        auto text = runtime->world().takeAudio();
        return env->NewStringUTF(text.c_str());
    } catch (const std::exception& e) {
        report(env, e);
        return nullptr;
    }
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_bigbluebubble_msm1_MSMActivity_nativeTakeNotice(JNIEnv* env, jclass) {
    try {
        auto text = runtime->world().takeNotice();
        return env->NewStringUTF(text.c_str());
    } catch (const std::exception& e) {
        report(env, e);
        return nullptr;
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_bigbluebubble_msm1_MSMActivity_nativeSelectMonster(JNIEnv* env, jclass, jstring type) {
    try {
        runtime->world().select(string(env, type));
    } catch (const std::exception& e) {
        report(env, e);
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_bigbluebubble_msm1_MSMActivity_nativeZoom(JNIEnv* env, jclass, jfloat factor) {
    try {
        runtime->world().zoom(factor);
    } catch (const std::exception& e) {
        report(env, e);
    }
}

extern "C" JNIEXPORT void JNICALL Java_com_bigbluebubble_msm1_MSMActivity_nativeTouch(
    JNIEnv* env, jclass, jint phase, jfloat x, jfloat y) {
    try {
        runtime->world().touch(phase, x, y);
    } catch (const std::exception& e) {
        report(env, e);
    }
}

extern "C" JNIEXPORT void JNICALL Java_com_bigbluebubble_msm1_MSMActivity_nativeBack(JNIEnv* env,
                                                                                     jclass) {
    try {
        if (runtime)
            runtime->world().back();
    } catch (const std::exception& e) {
        report(env, e);
    }
}
