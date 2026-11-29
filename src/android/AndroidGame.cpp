#include "game/Game.h"
#include <jni.h>
#include <memory>
#include <stdexcept>

namespace {
    std::unique_ptr<msm::Game> game;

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
        game.reset();
        game = std::make_unique<msm::Game>(string(env, assets), string(env, saves));
    } catch (const std::exception& e) {
        report(env, e);
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_bigbluebubble_msm1_MSMActivity_nativeResize(JNIEnv* env, jclass, jint width, jint height) {
    try {
        if (game)
            game->resize(width, height);
    } catch (const std::exception& e) {
        report(env, e);
    }
}

extern "C" JNIEXPORT void JNICALL Java_com_bigbluebubble_msm1_MSMActivity_nativeTick(JNIEnv* env,
                                                                                     jclass,
                                                                                     jfloat dt) {
    try {
        if (game)
            game->tick(dt);
    } catch (const std::exception& e) {
        report(env, e);
    }
}

extern "C" JNIEXPORT void JNICALL Java_com_bigbluebubble_msm1_MSMActivity_nativePause(JNIEnv*,
                                                                                      jclass) {
    if (game)
        game->pause();
}

extern "C" JNIEXPORT void JNICALL Java_com_bigbluebubble_msm1_MSMActivity_nativeResume(JNIEnv*,
                                                                                       jclass) {
    if (game)
        game->resume();
}

extern "C" JNIEXPORT void JNICALL Java_com_bigbluebubble_msm1_MSMActivity_nativeStop(JNIEnv*,
                                                                                     jclass) {
    game.reset();
}

extern "C" JNIEXPORT jfloat JNICALL Java_com_bigbluebubble_msm1_MSMActivity_nativeLoadingProgress(
    JNIEnv*, jclass) {
    return game ? game->loadingProgress() : 0.f;
}
