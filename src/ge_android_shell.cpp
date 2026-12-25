// ge - ReXGlue Recompiled Project
//
// The game asking things of its Android shell. See ge_android_shell.h.
// Compiled on Android only.

#include "ge_android_shell.h"

#if defined(__ANDROID__)

#include <android/log.h>
#include <jni.h>

#include <mutex>
#include <utility>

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

int HeatStatus() {
  ActivityCall call("heat status", "heatStatus", "()I");
  if (!call.ready()) {
    return -1;
  }
  const jint status = call.env()->CallIntMethod(call.activity(), call.method());
  return status >= 0 && status <= 6 ? static_cast<int>(status) : -1;
}

int BatteryStatus() {
  ActivityCall call("battery status", "batteryStatus", "()I");
  if (!call.ready()) {
    return -1;
  }
  return static_cast<int>(call.env()->CallIntMethod(call.activity(), call.method()));
}

bool Clock24() {
  ActivityCall call("clock style", "clock24", "()Z");
  if (!call.ready()) {
    return true;
  }
  return call.env()->CallBooleanMethod(call.activity(), call.method()) == JNI_TRUE;
}

bool ShareLogs() {
  REXKRNL_INFO("GESHELL sharing the logs");
  // So that what is packed ends with what has just happened.
  rex::FlushLogging();
  ActivityCall call("share logs", "shareLogs", "()Z");
  if (!call.ready()) {
    return false;
  }
  return call.env()->CallBooleanMethod(call.activity(), call.method()) == JNI_TRUE;
}

bool PublishScreenshot(const std::string& path) {
  ActivityCall call("publish screenshot", "publishScreenshot", "(Ljava/lang/String;)Z");
  if (!call.ready()) {
    return false;
  }
  jstring jpath = call.env()->NewStringUTF(path.c_str());
  if (jpath == nullptr) {
    call.Fail("the path could not be passed");
    return false;
  }
  const bool moved =
      call.env()->CallBooleanMethod(call.activity(), call.method(), jpath) == JNI_TRUE;
  call.env()->DeleteLocalRef(jpath);
  return moved;
}

int ScreenRotation() {
  ActivityCall call("screen rotation", "screenRotation", "()I");
  if (!call.ready()) {
    return 0;
  }
  const jint quarters = call.env()->CallIntMethod(call.activity(), call.method());
  return quarters >= 0 && quarters <= 3 ? static_cast<int>(quarters) : 0;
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

void RequestSaves() {
  REXKRNL_INFO("GESHELL asking for the saved games screen");
  rex::FlushLogging();  // the shell ends the process
  ActivityCall call("saved games screen", "requestSaves", "()V");
  if (!call.ready()) {
    return;
  }
  call.env()->CallVoidMethod(call.activity(), call.method());
}

void RequestOnline() {
  REXKRNL_INFO("GESHELL asking for the online play screen");
  rex::FlushLogging();  // the shell ends the process
  ActivityCall call("online play screen", "requestOnline", "()V");
  if (!call.ready()) {
    return;
  }
  call.env()->CallVoidMethod(call.activity(), call.method());
}

void Rumble(int left, int right, int with) {
  ActivityCall call("rumble", "rumble", "(III)V");
  if (!call.ready()) {
    return;
  }
  call.env()->CallVoidMethod(call.activity(), call.method(), static_cast<jint>(left),
                             static_cast<jint>(right), static_cast<jint>(with));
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

namespace {

std::mutex g_away_mutex;
std::function<void(bool)> g_away_handler;

// GoldenEyeActivity.nativeAppAway, on Android's main thread.
void JNICALL NativeAppAway(JNIEnv*, jobject, jboolean away) {
  std::function<void(bool)> handler;
  {
    std::lock_guard<std::mutex> lock(g_away_mutex);
    handler = g_away_handler;
  }
  if (handler) {
    handler(away != JNI_FALSE);
  }
}

}  // namespace

void SetAwayHandler(std::function<void(bool away)> handler) {
  std::lock_guard<std::mutex> lock(g_away_mutex);
  g_away_handler = std::move(handler);
}

void RegisterNatives() {
  // Runs before the log file is open, so failures go to Android's own log.
  JNIEnv* env = rex::GetAndroidJniEnv();
  jobject activity = rex::GetAndroidActivity();
  if (env == nullptr || activity == nullptr) {
    __android_log_print(ANDROID_LOG_ERROR, "GESHELL", "RegisterNatives skipped: no JNI env/activity");
    return;
  }
  jclass cls = env->GetObjectClass(activity);
  if (cls == nullptr) {
    __android_log_print(ANDROID_LOG_ERROR, "GESHELL", "RegisterNatives skipped: no activity class");
    return;
  }
  static const JNINativeMethod kMethods[] = {
      {"nativeAppAway", "(Z)V", reinterpret_cast<void*>(&NativeAppAway)},
  };
  const jint rc = env->RegisterNatives(cls, kMethods, sizeof(kMethods) / sizeof(kMethods[0]));
  if (rc != JNI_OK || env->ExceptionCheck()) {
    env->ExceptionClear();
    // The shell catches the missing method: the game then simply does not
    // stand still when the app is left.
    __android_log_print(ANDROID_LOG_ERROR, "GESHELL", "RegisterNatives failed (rc=%d)",
                        static_cast<int>(rc));
  }
  env->DeleteLocalRef(cls);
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
