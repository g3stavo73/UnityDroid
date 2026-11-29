#ifdef __ANDROID__

#include <jni.h>

#include <android/log.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>

#include <memory>
#include <string>

#include "unitydroid/render_host.hpp"
#include "unitydroid/session.hpp"
#include "unitydroid/session_registry.hpp"
#include "unitydroid/version.hpp"

// Lifetime: the Kotlin side holds a handle, never a pointer. Every call resolves
// the handle through a registry that never reuses identifiers and hands out a
// shared_ptr, so a call that races with destroy() either sees a live session or
// no session at all. Exceptions never cross this boundary: every entry point is
// wrapped, and a refusal is reported through the return value and the session
// log instead of a Java exception.
namespace {

using unitydroid::BackendPreference;
using unitydroid::GraphicsCapabilities;
using unitydroid::InputEvent;
using unitydroid::InputKind;
using unitydroid::RuntimeSession;
using unitydroid::SessionRegistry;

constexpr const char* kLogTag = "UnityDroid";
constexpr std::size_t kMaxDeviceNameBytes = 128;
constexpr std::size_t kMaxFailureReasonBytes = 512;
constexpr jint kMaxTextureSizeLimit = 65536;

SessionRegistry& Registry() {
  static SessionRegistry registry;
  return registry;
}

// One EGL/OpenGL ES renderer per session handle. Kept apart from the session
// model so the deterministic lifecycle stays free of threads and GPU state.
unitydroid::RenderHost& Renderers() {
  static unitydroid::RenderHost host([] { return unitydroid::CreateGlesDevice(); });
  return host;
}

ANativeWindow* WindowFromSurface(JNIEnv* env, jobject surface) {
  if (surface == nullptr) return nullptr;
  return ANativeWindow_fromSurface(env, surface);
}

std::string ToString(JNIEnv* env, jstring value) {
  if (value == nullptr) return {};
  const char* chars = env->GetStringUTFChars(value, nullptr);
  if (chars == nullptr) return {};
  std::string result(chars);
  env->ReleaseStringUTFChars(value, chars);
  return result;
}

jstring NewString(JNIEnv* env, const std::string& value) {
  return env->NewStringUTF(value.c_str());
}

bool ValidPreference(jint value) {
  return value >= static_cast<jint>(BackendPreference::Auto) &&
         value <= static_cast<jint>(BackendPreference::ForceOpenGLES3);
}

bool ValidInputKind(jint value) {
  return value >= static_cast<jint>(InputKind::PointerDown) &&
         value <= static_cast<jint>(InputKind::KeyUp);
}

// Runs `body`, converting any C++ exception into the fallback value. Letting an
// exception cross the boundary would abort the process on ART, so this wrapper
// is not optional politeness.
template <typename Body>
auto Guard(const char* entry, Body body) -> decltype(body()) {
  using Result = decltype(body());
  try {
    return body();
  } catch (const std::exception& error) {
    __android_log_print(ANDROID_LOG_ERROR, kLogTag, "%s threw: %s", entry, error.what());
  } catch (...) {
    __android_log_print(ANDROID_LOG_ERROR, kLogTag, "%s threw an unknown exception", entry);
  }
  return Result{};
}

}  // namespace

extern "C" {

JNIEXPORT jint JNICALL
Java_dev_unitydroid_runtime_NativeRuntime_nativeBridgeApiVersion(JNIEnv*, jclass) {
  return unitydroid::kBridgeApiVersion;
}

JNIEXPORT jstring JNICALL
Java_dev_unitydroid_runtime_NativeRuntime_nativeVersion(JNIEnv* env, jclass) {
  return Guard("nativeVersion", [&] { return NewString(env, unitydroid::VersionString()); });
}

JNIEXPORT jlong JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeCreate(
    JNIEnv* env, jclass, jboolean vulkan, jboolean opengl_es3, jboolean validation_layer,
    jint max_texture_size, jstring device_name, jint preference) {
  return Guard("nativeCreate", [&]() -> jlong {
    if (!ValidPreference(preference) || max_texture_size < 0 ||
        max_texture_size > kMaxTextureSizeLimit) {
      __android_log_print(ANDROID_LOG_ERROR, kLogTag,
                          "nativeCreate refused: preference=%d max_texture_size=%d", preference,
                          max_texture_size);
      return 0;
    }
    GraphicsCapabilities capabilities;
    capabilities.vulkan = vulkan == JNI_TRUE;
    capabilities.opengl_es3 = opengl_es3 == JNI_TRUE;
    capabilities.vulkan_validation_layer = validation_layer == JNI_TRUE;
    capabilities.max_texture_size = max_texture_size;
    capabilities.device_name = ToString(env, device_name).substr(0, kMaxDeviceNameBytes);
    auto session = std::make_shared<RuntimeSession>(capabilities,
                                                    static_cast<BackendPreference>(preference));
    return static_cast<jlong>(Registry().Register(std::move(session)));
  });
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeDestroy(JNIEnv*, jclass,
                                                                                  jlong handle) {
  const bool destroyed = Guard("nativeDestroy", [&] {
    return Registry().Destroy(static_cast<SessionRegistry::Handle>(handle));
  });
  return destroyed ? JNI_TRUE : JNI_FALSE;
}

#define UNITYDROID_SESSION_CALL(entry, fallback, body)                              \
  Guard(entry, [&]() -> decltype(fallback) {                                        \
    auto session = Registry().Acquire(static_cast<SessionRegistry::Handle>(handle)); \
    if (!session) return fallback;                                                  \
    body                                                                            \
  })

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeInitialize(
    JNIEnv*, jclass, jlong handle) {
  const bool ok = UNITYDROID_SESSION_CALL("nativeInitialize", false,
                                          { return session->Initialize(); });
  return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeConfigure(
    JNIEnv*, jclass, jlong handle, jint width, jint height, jfloat dpi_scale) {
  const bool ok = UNITYDROID_SESSION_CALL("nativeConfigure", false,
                                          { return session->Configure(width, height, dpi_scale); });
  return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeSurfaceCreated(
    JNIEnv*, jclass, jlong handle, jint width, jint height) {
  const bool ok = UNITYDROID_SESSION_CALL("nativeSurfaceCreated", false,
                                          { return session->SurfaceCreated(width, height); });
  return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeSurfaceResized(
    JNIEnv*, jclass, jlong handle, jint width, jint height) {
  const bool ok = UNITYDROID_SESSION_CALL("nativeSurfaceResized", false,
                                          { return session->SurfaceResized(width, height); });
  return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeSurfaceLost(JNIEnv*,
                                                                                       jclass,
                                                                                       jlong handle) {
  const bool ok =
      UNITYDROID_SESSION_CALL("nativeSurfaceLost", false, { return session->SurfaceLost(); });
  return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeAppResumed(JNIEnv*,
                                                                                      jclass,
                                                                                      jlong handle) {
  const bool ok =
      UNITYDROID_SESSION_CALL("nativeAppResumed", false, { return session->OnAppResumed(); });
  return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeAppPaused(JNIEnv*,
                                                                                     jclass,
                                                                                     jlong handle) {
  const bool ok =
      UNITYDROID_SESSION_CALL("nativeAppPaused", false, { return session->OnAppPaused(); });
  return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeResume(JNIEnv*, jclass,
                                                                                  jlong handle) {
  const bool ok =
      UNITYDROID_SESSION_CALL("nativeResume", false, { return session->Resume(); });
  return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativePause(JNIEnv*, jclass,
                                                                                 jlong handle) {
  const bool ok = UNITYDROID_SESSION_CALL("nativePause", false, { return session->Pause(); });
  return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeTick(JNIEnv*, jclass,
                                                                                jlong handle,
                                                                                jdouble timestamp) {
  const bool ok =
      UNITYDROID_SESSION_CALL("nativeTick", false, { return session->Tick(timestamp); });
  return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeInput(
    JNIEnv*, jclass, jlong handle, jint kind, jint pointer_id, jfloat x, jfloat y, jfloat pressure,
    jint key_code) {
  // Refuse an out-of-range enum before it reaches the session: casting an
  // arbitrary int to InputKind would produce an event the core cannot name.
  if (!ValidInputKind(kind)) return JNI_FALSE;
  const bool ok = UNITYDROID_SESSION_CALL("nativeInput", false, {
    InputEvent event;
    event.kind = static_cast<InputKind>(kind);
    event.pointer_id = pointer_id;
    event.x = x;
    event.y = y;
    event.pressure = pressure;
    event.key_code = key_code;
    session->OnInput(event);
    return true;
  });
  return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeFail(JNIEnv* env, jclass,
                                                                               jlong handle,
                                                                               jstring reason) {
  const bool ok = UNITYDROID_SESSION_CALL("nativeFail", false, {
    session->Fail(ToString(env, reason).substr(0, kMaxFailureReasonBytes));
    return true;
  });
  return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeStop(JNIEnv*, jclass,
                                                                                jlong handle) {
  const bool ok = UNITYDROID_SESSION_CALL("nativeStop", false, { return session->Stop(); });
  return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jstring JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeState(JNIEnv* env, jclass,
                                                                                jlong handle) {
  return Guard("nativeState", [&]() -> jstring {
    auto session = Registry().Acquire(static_cast<SessionRegistry::Handle>(handle));
    return NewString(env, session ? unitydroid::ToString(session->state()) : "uninitialized");
  });
}

JNIEXPORT jstring JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeBackend(JNIEnv* env,
                                                                                  jclass,
                                                                                  jlong handle) {
  return Guard("nativeBackend", [&]() -> jstring {
    auto session = Registry().Acquire(static_cast<SessionRegistry::Handle>(handle));
    return NewString(env, session ? unitydroid::ToString(session->backend()) : "none");
  });
}

JNIEXPORT jstring JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeReport(JNIEnv* env,
                                                                                 jclass,
                                                                                 jlong handle) {
  return Guard("nativeReport", [&]() -> jstring {
    auto session = Registry().Acquire(static_cast<SessionRegistry::Handle>(handle));
    return NewString(env, session ? session->ToJson() : "{}");
  });
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeRenderAttach(
    JNIEnv* env, jclass, jlong handle, jobject surface) {
  return Guard("nativeRenderAttach", [&]() -> jboolean {
    ANativeWindow* window = WindowFromSurface(env, surface);
    if (window == nullptr) return JNI_FALSE;
    std::string error;
    const bool started =
        Renderers().Start(static_cast<long>(handle), window, &error);
    if (!started) {
      __android_log_print(ANDROID_LOG_WARN, kLogTag, "render attach refused: %s", error.c_str());
      ANativeWindow_release(window);
      return JNI_FALSE;
    }
    return JNI_TRUE;
  });
}

JNIEXPORT void JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeRenderDetach(JNIEnv*, jclass,
                                                                                    jlong handle) {
  (void)Guard("nativeRenderDetach", [&]() -> jboolean {
    Renderers().Stop(static_cast<long>(handle));
    return JNI_TRUE;
  });
}

JNIEXPORT void JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeRenderSuspend(JNIEnv*,
                                                                                     jclass,
                                                                                     jlong handle) {
  (void)Guard("nativeRenderSuspend", [&]() -> jboolean {
    Renderers().Suspend(static_cast<long>(handle));
    return JNI_TRUE;
  });
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeRenderResume(
    JNIEnv* env, jclass, jlong handle, jobject surface) {
  return Guard("nativeRenderResume", [&]() -> jboolean {
    ANativeWindow* window = WindowFromSurface(env, surface);
    if (window == nullptr) return JNI_FALSE;
    std::string error;
    const bool resumed = Renderers().Resume(static_cast<long>(handle), window, &error);
    // Resume keeps the window when it succeeds; release only when it did not take it.
    ANativeWindow_release(window);
    if (!resumed) {
      __android_log_print(ANDROID_LOG_WARN, kLogTag, "render resume refused: %s", error.c_str());
      return JNI_FALSE;
    }
    return JNI_TRUE;
  });
}

JNIEXPORT void JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeRenderResize(
    JNIEnv*, jclass, jlong handle, jint width, jint height) {
  (void)Guard("nativeRenderResize", [&]() -> jboolean {
    Renderers().Resize(static_cast<long>(handle), width, height);
    return JNI_TRUE;
  });
}

JNIEXPORT jstring JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeRenderStats(JNIEnv* env,
                                                                                       jclass,
                                                                                       jlong handle) {
  return Guard("nativeRenderStats", [&]() -> jstring {
    return NewString(env, Renderers().StatsJson(static_cast<long>(handle)));
  });
}

}  // extern "C"

#endif  // __ANDROID__
