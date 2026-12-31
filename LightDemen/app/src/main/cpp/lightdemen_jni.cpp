#include <jni.h>
#include <android/log.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>

#include "model_loader.h"
#include "renderer.h"

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#define LD_TAG "LightDemenJNI"
#define LD_LOGI(...) __android_log_print(ANDROID_LOG_INFO, LD_TAG, __VA_ARGS__)
#define LD_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LD_TAG, __VA_ARGS__)

namespace {

std::mutex gApiMutex;
std::unique_ptr<ld::Renderer> gRenderer;
std::atomic<ld::Renderer*> gActiveRenderer{nullptr};
std::thread gRenderThread;
std::atomic<bool> gRunning{false};
std::atomic<bool> gPaused{false};
ANativeWindow* gWindow = nullptr;

std::string jstringToStd(JNIEnv* env, jstring value) {
    if (!value) return {};
    const char* chars = env->GetStringUTFChars(value, nullptr);
    if (!chars) return {};
    std::string result(chars);
    env->ReleaseStringUTFChars(value, chars);
    return result;
}

jstring stdToJstring(JNIEnv* env, const std::string& value) {
    return env->NewStringUTF(value.c_str());
}

void renderLoop() {
    while (gRunning.load()) {
        if (gPaused.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(24));
            continue;
        }
        ld::Renderer* renderer = gActiveRenderer.load();
        if (!renderer) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            continue;
        }
        // renderFrame is internally synchronized with the control methods. The
        // renderer instance outlives this thread because nativeDestroy joins it
        // before deleting the Renderer.
        renderer->renderFrame();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

} // namespace

extern "C" {

JNIEXPORT jstring JNICALL
Java_com_sagroups_lightdemen_NativeBridge_nativeCreate(JNIEnv* env, jclass) {
    std::lock_guard<std::mutex> lock(gApiMutex);
    if (gRenderer) {
        return stdToJstring(env, gRenderer->rendererInfo());
    }
    auto renderer = std::make_unique<ld::Renderer>();
    std::string error;
    if (!renderer->initialize(error)) {
        LD_LOGE("Renderer initialization failed: %s", error.c_str());
        return stdToJstring(env, "ERR|" + error);
    }
    gRenderer = std::move(renderer);
    gActiveRenderer.store(gRenderer.get());
    gPaused.store(false);
    gRunning.store(true);
    gRenderThread = std::thread(renderLoop);
    const std::string info = gRenderer->rendererInfo();
    LD_LOGI("Native engine created: %s", info.c_str());
    return stdToJstring(env, info);
}

JNIEXPORT void JNICALL
Java_com_sagroups_lightdemen_NativeBridge_nativeDestroy(JNIEnv*, jclass) {
    // Stop the render thread without holding gApiMutex: the thread may be
    // waiting on it at the top of its loop, and Renderer methods take their
    // own lock. The renderer stays alive until the join completes.
    gPaused.store(true);
    gRunning.store(false);
    if (gRenderThread.joinable()) {
        gRenderThread.join();
    }

    std::lock_guard<std::mutex> lock(gApiMutex);
    gActiveRenderer.store(nullptr);
    if (gRenderer) {
        gRenderer->detachWindow();
        gRenderer->shutdown();
        gRenderer.reset();
    }
    if (gWindow) {
        ANativeWindow_release(gWindow);
        gWindow = nullptr;
    }
    gPaused.store(false);
}

JNIEXPORT void JNICALL
Java_com_sagroups_lightdemen_NativeBridge_nativeSurfaceCreated(JNIEnv* env, jclass, jobject surface) {
    std::lock_guard<std::mutex> lock(gApiMutex);
    if (!gRenderer || !surface) return;

    if (gWindow) {
        gRenderer->detachWindow();
        ANativeWindow_release(gWindow);
        gWindow = nullptr;
    }

    ANativeWindow* window = ANativeWindow_fromSurface(env, surface);
    if (!window) {
        LD_LOGE("ANativeWindow_fromSurface returned null");
        return;
    }
    std::string error;
    if (!gRenderer->attachWindow(window, error)) {
        LD_LOGE("attachWindow failed: %s", error.c_str());
        ANativeWindow_release(window);
        return;
    }
    gWindow = window;
    LD_LOGI("Surface attached");
}

JNIEXPORT void JNICALL
Java_com_sagroups_lightdemen_NativeBridge_nativeSurfaceDestroyed(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lock(gApiMutex);
    if (gRenderer) gRenderer->detachWindow();
    if (gWindow) {
        ANativeWindow_release(gWindow);
        gWindow = nullptr;
    }
    LD_LOGI("Surface detached");
}

JNIEXPORT void JNICALL
Java_com_sagroups_lightdemen_NativeBridge_nativeSurfaceChanged(JNIEnv*, jclass, jint, jint) {
    std::lock_guard<std::mutex> lock(gApiMutex);
    if (gRenderer) gRenderer->requestResize();
}

JNIEXPORT void JNICALL
Java_com_sagroups_lightdemen_NativeBridge_nativeSetActive(JNIEnv*, jclass, jboolean active) {
    gPaused.store(!active);
    std::lock_guard<std::mutex> lock(gApiMutex);
    if (gRenderer) gRenderer->setActive(active == JNI_TRUE);
}

JNIEXPORT jstring JNICALL
Java_com_sagroups_lightdemen_NativeBridge_nativeLoadModel(JNIEnv* env, jclass, jstring path) {
    const std::string nativePath = jstringToStd(env, path);
    if (nativePath.empty()) return stdToJstring(env, "ERR|Empty model path");

    const auto started = std::chrono::steady_clock::now();
    ld::ModelData model;
    const std::string error = ld::loadModelFile(nativePath, model);
    if (!error.empty()) {
        return stdToJstring(env, "ERR|" + error);
    }

    std::lock_guard<std::mutex> lock(gApiMutex);
    if (!gRenderer) {
        return stdToJstring(env, "ERR|Renderer is not initialized");
    }
    std::string result = gRenderer->uploadModel(std::move(model));
    if (result.rfind("OK|", 0) == 0) {
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() - started).count();
        result += "|" + std::to_string(ms);
        if (gRenderer) gRenderer->resetCameraForNewModel();
    }
    return stdToJstring(env, result);
}

JNIEXPORT jstring JNICALL
Java_com_sagroups_lightdemen_NativeBridge_nativeLoadDemo(JNIEnv* env, jclass) {
    const auto started = std::chrono::steady_clock::now();
    ld::ModelData model = ld::buildDemoModel();
    std::lock_guard<std::mutex> lock(gApiMutex);
    if (!gRenderer) {
        return stdToJstring(env, "ERR|Renderer is not initialized");
    }
    std::string result = gRenderer->uploadModel(std::move(model));
    if (result.rfind("OK|", 0) == 0) {
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::steady_clock::now() - started).count();
        result += "|" + std::to_string(ms);
        gRenderer->resetCameraForNewModel();
    }
    return stdToJstring(env, result);
}

JNIEXPORT void JNICALL
Java_com_sagroups_lightdemen_NativeBridge_nativeSetMode(JNIEnv*, jclass, jint mode) {
    std::lock_guard<std::mutex> lock(gApiMutex);
    if (gRenderer) gRenderer->setMode(mode);
}

JNIEXPORT void JNICALL
Java_com_sagroups_lightdemen_NativeBridge_nativeSetWireframe(JNIEnv*, jclass, jboolean enabled) {
    std::lock_guard<std::mutex> lock(gApiMutex);
    if (gRenderer) gRenderer->setWireframe(enabled == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_com_sagroups_lightdemen_NativeBridge_nativeSetGrid(JNIEnv*, jclass, jboolean enabled) {
    std::lock_guard<std::mutex> lock(gApiMutex);
    if (gRenderer) gRenderer->setShowGrid(enabled == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_com_sagroups_lightdemen_NativeBridge_nativeSetAutoRotate(JNIEnv*, jclass, jboolean enabled) {
    std::lock_guard<std::mutex> lock(gApiMutex);
    if (gRenderer) gRenderer->setAutoRotate(enabled == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_com_sagroups_lightdemen_NativeBridge_nativeSetSolidStyle(JNIEnv*, jclass, jint style) {
    std::lock_guard<std::mutex> lock(gApiMutex);
    if (gRenderer) gRenderer->setSolidStyle(style);
}

JNIEXPORT void JNICALL
Java_com_sagroups_lightdemen_NativeBridge_nativeSetMaterialOverride(JNIEnv*, jclass, jint index) {
    std::lock_guard<std::mutex> lock(gApiMutex);
    if (gRenderer) gRenderer->setMaterialOverride(index);
}

JNIEXPORT void JNICALL
Java_com_sagroups_lightdemen_NativeBridge_nativeSetRenderPreset(JNIEnv*, jclass, jint preset) {
    std::lock_guard<std::mutex> lock(gApiMutex);
    if (gRenderer) gRenderer->setRenderPreset(preset);
}

JNIEXPORT void JNICALL
Java_com_sagroups_lightdemen_NativeBridge_nativeSetExposure(JNIEnv*, jclass, jfloat exposure) {
    std::lock_guard<std::mutex> lock(gApiMutex);
    if (gRenderer) gRenderer->setExposure(exposure);
}

JNIEXPORT void JNICALL
Java_com_sagroups_lightdemen_NativeBridge_nativeOrbit(JNIEnv*, jclass, jfloat dx, jfloat dy) {
    std::lock_guard<std::mutex> lock(gApiMutex);
    if (gRenderer) gRenderer->orbit(dx, dy);
}

JNIEXPORT void JNICALL
Java_com_sagroups_lightdemen_NativeBridge_nativeZoom(JNIEnv*, jclass, jfloat scale) {
    std::lock_guard<std::mutex> lock(gApiMutex);
    if (gRenderer) gRenderer->zoom(scale);
}

JNIEXPORT void JNICALL
Java_com_sagroups_lightdemen_NativeBridge_nativePan(JNIEnv*, jclass, jfloat dxNorm, jfloat dyNorm) {
    std::lock_guard<std::mutex> lock(gApiMutex);
    if (gRenderer) gRenderer->pan(dxNorm, dyNorm);
}

JNIEXPORT void JNICALL
Java_com_sagroups_lightdemen_NativeBridge_nativeResetCamera(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> lock(gApiMutex);
    if (gRenderer) gRenderer->resetCamera();
}

JNIEXPORT jboolean JNICALL
Java_com_sagroups_lightdemen_NativeBridge_nativeRequestScreenshot(JNIEnv* env, jclass, jstring path) {
    const std::string nativePath = jstringToStd(env, path);
    if (nativePath.empty()) return JNI_FALSE;
    std::lock_guard<std::mutex> lock(gApiMutex);
    if (!gRenderer) return JNI_FALSE;
    return gRenderer->requestScreenshot(nativePath) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jstring JNICALL
Java_com_sagroups_lightdemen_NativeBridge_nativeGetStatus(JNIEnv* env, jclass) {
    std::lock_guard<std::mutex> lock(gApiMutex);
    if (!gRenderer) return stdToJstring(env, "ERR|Renderer not created");
    return stdToJstring(env, gRenderer->statusString());
}

} // extern "C"
