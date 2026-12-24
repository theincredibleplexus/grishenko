// ge - ReXGlue Recompiled Project
//
// The game asking things of its Android shell. See ge_android_shell.h.
// Compiled on Android only.

#include "ge_android_shell.h"

#if defined(__ANDROID__)

#include <jni.h>

#include <rex/logging/api.h>  // rex::FlushLogging
#include <rex/logging/macros.h>
#include <rex/platform_android_jni.h>  // GetAndroidJniEnv / GetAndroidActivity

namespace ge::shell {
namespace {

// One call to a method of the activity. Looks the method up, and on the way
// out clears any Java exception, frees what it took and says what went wrong.
class ActivityCall {
 public:
  ActivityCall(const char* what, const char* method, const char* signature) : what_(what) {
    env_ = rex::GetAndroidJniEnv();
    activity_ = rex::GetAndroidActivity();
    if (env_ == nullptr || activity_ == nullptr) {
      failed_ = "no JNI environment or activity";
      return;
    }
    cls_ = env_->GetObjectClass(activity_);
    method_ = cls_ != nullptr ? env_->GetMethodID(cls_, method, signature) : nullptr;
    if (method_ == nullptr) {
      failed_ = "the activity has no such method";
    }
  }

  ~ActivityCall() {
    if (env_ != nullptr) {
      if (env_->ExceptionCheck()) {
        env_->ExceptionClear();
        if (failed_ == nullptr) {
          failed_ = "the activity's method threw";
        }
      }
      if (cls_ != nullptr) {
        env_->DeleteLocalRef(cls_);
      }
    }
    if (failed_ != nullptr) {
      REXKRNL_WARN("GESHELL {} failed: {}", what_, failed_);
    }
  }

  ActivityCall(const ActivityCall&) = delete;
  ActivityCall& operator=(const ActivityCall&) = delete;

  bool ready() const { return failed_ == nullptr; }
  void Fail(const char* step) { failed_ = step; }
  JNIEnv* env() const { return env_; }
  jobject activity() const { return activity_; }
  jmethodID method() const { return method_; }

 private:
  const char* what_;
  const char* failed_ = nullptr;
  JNIEnv* env_ = nullptr;
  jobject activity_ = nullptr;
  jclass cls_ = nullptr;
  jmethodID method_ = nullptr;
};

}  // namespace

void SetMenuOpen(bool open) {
  ActivityCall call("menu open/closed", "setMenuOpen", "(Z)V");
  if (!call.ready()) {
    return;
  }
  call.env()->CallVoidMethod(call.activity(), call.method(),
                             static_cast<jboolean>(open ? JNI_TRUE : JNI_FALSE));
}

namespace {

// Calls a method of the activity that takes nothing and returns int[].
std::vector<int> IntList(const char* what, const char* method) {
  std::vector<int> values;
  ActivityCall call(what, method, "()[I");
  if (!call.ready()) {
    return values;
  }
  JNIEnv* env = call.env();
  auto array = static_cast<jintArray>(env->CallObjectMethod(call.activity(), call.method()));
  if (env->ExceptionCheck()) {
    return values;  // reported and cleared on the way out
  }
  if (array == nullptr) {
    call.Fail("the activity gave no list");
    return values;
  }
  const jsize count = env->GetArrayLength(array);
  if (count > 0 && count <= 64) {
    std::vector<jint> raw(static_cast<size_t>(count));
    env->GetIntArrayRegion(array, 0, count, raw.data());
    if (!env->ExceptionCheck()) {
      values.assign(raw.begin(), raw.end());
    }
  }
  env->DeleteLocalRef(array);
  return values;
}

}  // namespace

std::vector<int> RefreshRates() { return IntList("refresh rates", "supportedRefreshRates"); }

Size ScreenSize() {
  const std::vector<int> values = IntList("screen size", "screenSize");
  if (values.size() != 2 || values[0] <= 0 || values[1] <= 0) {
    return {};
  }
  return {values[0], values[1]};
}

void RequestChangeFolder() {
  REXKRNL_INFO("GESHELL asking for the setup screen (change game folder)");
  // The shell ends the process; get the log, and the settings trail just
  // written, onto disk first.
  rex::FlushLogging();
  ActivityCall call("change game folder", "requestChangeFolder", "()V");
  if (!call.ready()) {
    return;
  }
  call.env()->CallVoidMethod(call.activity(), call.method());
}

void RequestQuit() {
  REXKRNL_INFO("GESHELL asking the shell to close the game");
  rex::FlushLogging();
  ActivityCall call("quit", "requestQuit", "()V");
  if (!call.ready()) {
    return;
  }
  call.env()->CallVoidMethod(call.activity(), call.method());
}

bool GameOnScreen() {
  ActivityCall call("game on screen", "gameOnScreen", "()Z");
  if (!call.ready()) {
    return true;
  }
  const jboolean on = call.env()->CallBooleanMethod(call.activity(), call.method());
  if (call.env()->ExceptionCheck()) {
    return true;  // reported and cleared on the way out
  }
  return on != JNI_FALSE;
}

}  // namespace ge::shell

#endif  // __ANDROID__
