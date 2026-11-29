#include "game/Game.h"
#include <jni.h>
#include <memory>
#include <stdexcept>
#include <android/native_window_jni.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include "sys/gfx/GlShaderProgram.h"
#include <algorithm>

namespace {
    std::unique_ptr<msm::Game> runtime;

    class Display {
      public:
        explicit Display(ANativeWindow* window) : window_(window) {
            try {
                display_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
                if (display_ == EGL_NO_DISPLAY || !eglInitialize(display_, nullptr, nullptr))
                    throw std::runtime_error("EGL initialization failed");
                const EGLint attributes[] = {EGL_SURFACE_TYPE,
                                             EGL_WINDOW_BIT,
                                             EGL_RENDERABLE_TYPE,
                                             EGL_OPENGL_ES2_BIT,
                                             EGL_RED_SIZE,
                                             8,
                                             EGL_GREEN_SIZE,
                                             8,
                                             EGL_BLUE_SIZE,
                                             8,
                                             EGL_ALPHA_SIZE,
                                             8,
                                             EGL_NONE};
                EGLConfig config{};
                EGLint count = 0, format = 0;
                if (!eglBindAPI(EGL_OPENGL_ES_API) ||
                    !eglChooseConfig(display_, attributes, &config, 1, &count) || !count ||
                    !eglGetConfigAttrib(display_, config, EGL_NATIVE_VISUAL_ID, &format))
                    throw std::runtime_error("No GLES2 window configuration");
                if (ANativeWindow_setBuffersGeometry(window_, 0, 0, format) < 0)
                    throw std::runtime_error("Cannot configure Android surface");
                surface_ = eglCreateWindowSurface(display_, config, window_, nullptr);
                const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
                context_ = eglCreateContext(display_, config, EGL_NO_CONTEXT, version);
                if (surface_ == EGL_NO_SURFACE || context_ == EGL_NO_CONTEXT ||
                    !eglMakeCurrent(display_, surface_, surface_, context_))
                    throw std::runtime_error("Cannot create GLES2 surface");
                eglSwapInterval(display_, 1);
                renderer_ = std::make_unique<sys::gfx::ProgrammableBatchRenderer>();
                renderer_->loadDecodedRGBA();
                renderer_->linearSampling = true;
            } catch (...) {
                release();
                throw;
            }
        }

        ~Display() {
            release();
        }

        void draw(msm::Game& game) {
            if (!eglMakeCurrent(display_, surface_, surface_, context_))
                throw std::runtime_error("Cannot activate GLES2 surface");
            EGLint w = 0, h = 0;
            if (!eglQuerySurface(display_, surface_, EGL_WIDTH, &w) ||
                !eglQuerySurface(display_, surface_, EGL_HEIGHT, &h) || w <= 0 || h <= 0)
                return;
            glDisable(GL_SCISSOR_TEST);
            glViewport(0, 0, w, h);
            glClearColor(.545f, .784f, .878f, 1.f);
            glClear(GL_COLOR_BUFFER_BIT);
            const int vw = std::min(w, h * 2), vh = vw / 2;
            if (vh <= 0)
                return;
            glViewport((w - vw) / 2, (h - vh) / 2, vw, vh);
            game.renderIslandGLES(*renderer_);
            if (!eglSwapBuffers(display_, surface_))
                throw std::runtime_error("GLES2 swap failed");
        }

      private:
        ANativeWindow* window_ = nullptr;
        EGLDisplay display_ = EGL_NO_DISPLAY;
        EGLSurface surface_ = EGL_NO_SURFACE;
        EGLContext context_ = EGL_NO_CONTEXT;
        std::unique_ptr<sys::gfx::ProgrammableBatchRenderer> renderer_;

        void release() noexcept {
            if (display_ != EGL_NO_DISPLAY) {
                if (context_ != EGL_NO_CONTEXT && surface_ != EGL_NO_SURFACE)
                    eglMakeCurrent(display_, surface_, surface_, context_);
                renderer_.reset();
                eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
                if (surface_ != EGL_NO_SURFACE)
                    eglDestroySurface(display_, surface_);
                if (context_ != EGL_NO_CONTEXT)
                    eglDestroyContext(display_, context_);
                eglTerminate(display_);
            }
            if (window_)
                ANativeWindow_release(window_);
            window_ = nullptr;
            display_ = EGL_NO_DISPLAY;
        }
    };

    std::unique_ptr<Display> display;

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
        display.reset();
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
    display.reset();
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
Java_com_bigbluebubble_msm1_MSMActivity_nativeAttachSurface(JNIEnv* env, jclass, jobject surface) {
    try {
        display.reset();
        if (!surface || !runtime)
            return;
        auto* window = ANativeWindow_fromSurface(env, surface);
        if (!window)
            throw std::runtime_error("Cannot acquire Android surface");
        display = std::make_unique<Display>(window);
    } catch (const std::exception& e) {
        report(env, e);
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_bigbluebubble_msm1_MSMActivity_nativeDetachSurface(JNIEnv*, jclass) {
    display.reset();
}

extern "C" JNIEXPORT void JNICALL
Java_com_bigbluebubble_msm1_MSMActivity_nativeRenderIsland(JNIEnv* env, jclass) {
    try {
        if (runtime && display)
            display->draw(*runtime);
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

extern "C" JNIEXPORT jboolean JNICALL
Java_com_bigbluebubble_msm1_MSMActivity_nativeAmbianceOff(JNIEnv*, jclass) {
    return !runtime || !runtime->authenticated() || runtime->world().ambianceOff();
}
