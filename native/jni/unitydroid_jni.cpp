#ifdef __ANDROID__

#include <jni.h>

#include <string>

#include "unitydroid/session.hpp"
#include "unitydroid/version.hpp"

// The Kotlin side owns the lifetime of the handle: create in onStart of the
// surface host, destroy in onDestroy. Every entry point tolerates a null handle
// so a late call from a torn-down activity cannot crash the process.
namespace {

using unitydroid::BackendPreference;
using unitydroid::GraphicsCapabilities;
using unitydroid::InputEvent;
using unitydroid::InputKind;
using unitydroid::RuntimeSession;

RuntimeSession* FromHandle(jlong handle) {
  return reinterpret_cast<RuntimeSession*>(handle);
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

}  // namespace

extern "C" {

JNIEXPORT jint JNICALL
Java_dev_unitydroid_runtime_NativeRuntime_nativeBridgeApiVersion(JNIEnv*, jclass) {
  return unitydroid::kBridgeApiVersion;
}

JNIEXPORT jstring JNICALL
Java_dev_unitydroid_runtime_NativeRuntime_nativeVersion(JNIEnv* env, jclass) {
  return NewString(env, unitydroid::VersionString());
}

JNIEXPORT jlong JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeCreate(
    JNIEnv* env, jclass, jboolean vulkan, jboolean opengl_es3, jboolean validation_layer,
    jint max_texture_size, jstring device_name, jint preference) {
  GraphicsCapabilities capabilities;
  capabilities.vulkan = vulkan == JNI_TRUE;
  capabilities.opengl_es3 = opengl_es3 == JNI_TRUE;
  capabilities.vulkan_validation_layer = validation_layer == JNI_TRUE;
  capabilities.max_texture_size = max_texture_size;
  capabilities.device_name = ToString(env, device_name);
  auto* session = new RuntimeSession(capabilities, static_cast<BackendPreference>(preference));
  return reinterpret_cast<jlong>(session);
}

JNIEXPORT void JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeDestroy(JNIEnv*, jclass,
                                                                              jlong handle) {
  delete FromHandle(handle);
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeInitialize(JNIEnv*,
                                                                                     jclass,
                                                                                     jlong handle) {
  RuntimeSession* session = FromHandle(handle);
  return session != nullptr && session->Initialize() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeConfigure(
    JNIEnv*, jclass, jlong handle, jint width, jint height, jfloat dpi_scale) {
  RuntimeSession* session = FromHandle(handle);
  return session != nullptr && session->Configure(width, height, dpi_scale) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeSurfaceCreated(
    JNIEnv*, jclass, jlong handle, jint width, jint height) {
  RuntimeSession* session = FromHandle(handle);
  return session != nullptr && session->SurfaceCreated(width, height) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeSurfaceResized(
    JNIEnv*, jclass, jlong handle, jint width, jint height) {
  RuntimeSession* session = FromHandle(handle);
  return session != nullptr && session->SurfaceResized(width, height) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeSurfaceLost(
    JNIEnv*, jclass, jlong handle) {
  RuntimeSession* session = FromHandle(handle);
  return session != nullptr && session->SurfaceLost() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeResume(JNIEnv*, jclass,
                                                                                 jlong handle) {
  RuntimeSession* session = FromHandle(handle);
  return session != nullptr && session->Resume() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativePause(JNIEnv*, jclass,
                                                                                jlong handle) {
  RuntimeSession* session = FromHandle(handle);
  return session != nullptr && session->Pause() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeTick(JNIEnv*, jclass,
                                                                               jlong handle,
                                                                               jdouble timestamp) {
  RuntimeSession* session = FromHandle(handle);
  return session != nullptr && session->Tick(timestamp) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeInput(
    JNIEnv*, jclass, jlong handle, jint kind, jint pointer_id, jfloat x, jfloat y, jfloat pressure,
    jint key_code) {
  RuntimeSession* session = FromHandle(handle);
  if (session == nullptr) return;
  InputEvent event;
  event.kind = static_cast<InputKind>(kind);
  event.pointer_id = pointer_id;
  event.x = x;
  event.y = y;
  event.pressure = pressure;
  event.key_code = key_code;
  session->OnInput(event);
}

JNIEXPORT void JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeFail(JNIEnv* env, jclass,
                                                                           jlong handle,
                                                                           jstring reason) {
  RuntimeSession* session = FromHandle(handle);
  if (session == nullptr) return;
  session->Fail(ToString(env, reason));
}

JNIEXPORT jboolean JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeStop(JNIEnv*, jclass,
                                                                               jlong handle) {
  RuntimeSession* session = FromHandle(handle);
  return session != nullptr && session->Stop() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jstring JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeState(JNIEnv* env, jclass,
                                                                               jlong handle) {
  RuntimeSession* session = FromHandle(handle);
  return NewString(env, session == nullptr ? "uninitialized" : unitydroid::ToString(session->state()));
}

JNIEXPORT jstring JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeBackend(JNIEnv* env,
                                                                                 jclass,
                                                                                 jlong handle) {
  RuntimeSession* session = FromHandle(handle);
  return NewString(env, session == nullptr ? "none" : unitydroid::ToString(session->backend()));
}

JNIEXPORT jstring JNICALL Java_dev_unitydroid_runtime_NativeRuntime_nativeReport(JNIEnv* env,
                                                                                jclass,
                                                                                jlong handle) {
  RuntimeSession* session = FromHandle(handle);
  return NewString(env, session == nullptr ? "{}" : session->ToJson());
}

}  // extern "C"

#endif  // __ANDROID__
