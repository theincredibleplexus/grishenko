/**
 ******************************************************************************
 * ReXGlue runtime - Android gamepad input driver
 ******************************************************************************
 * @author  Android backend, 2026
 */

#include <rex/input/android/android_input_driver.h>

#include <android/input.h>
#include <android/keycodes.h>
#include <jni.h>

#include <chrono>
#include <cstdio>
#include <cstring>

#include <rex/cvar.h>
#include <rex/input/flags.h>
#include <rex/input/input.h>
#include <rex/input/pad_slots.h>
#include <rex/logging.h>
#include <rex/platform_android_jni.h>
#include <rex/ui/window_android.h>


namespace rex::input::android {

namespace {

uint64_t NowMs() {
  return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                   std::chrono::steady_clock::now().time_since_epoch())
                                   .count());
}

// XInput thumbstick range is [-32768, 32767]; NDK stick axes are [-1, 1].
int16_t StickToAxis(float v) {
  if (v > 1.0f) {
    v = 1.0f;
  } else if (v < -1.0f) {
    v = -1.0f;
  }
  int32_t scaled = static_cast<int32_t>(v * 32767.0f);
  if (scaled > 32767) {
    scaled = 32767;
  } else if (scaled < -32768) {
    scaled = -32768;
  }
  return static_cast<int16_t>(scaled);
}

// XInput triggers are [0, 255]; NDK trigger axes are [0, 1].
uint8_t TriggerToByte(float v) {
  if (v > 1.0f) {
    v = 1.0f;
  } else if (v < 0.0f) {
    v = 0.0f;
  }
  return static_cast<uint8_t>(v * 255.0f + 0.5f);
}

uint16_t KeycodeToButton(int32_t keycode) {
  switch (keycode) {
    case AKEYCODE_BUTTON_A:
      return X_INPUT_GAMEPAD_A;
    case AKEYCODE_BUTTON_B:
      return X_INPUT_GAMEPAD_B;
    case AKEYCODE_BUTTON_X:
      return X_INPUT_GAMEPAD_X;
    case AKEYCODE_BUTTON_Y:
      return X_INPUT_GAMEPAD_Y;
    case AKEYCODE_BUTTON_L1:
      return X_INPUT_GAMEPAD_LEFT_SHOULDER;
    case AKEYCODE_BUTTON_R1:
      return X_INPUT_GAMEPAD_RIGHT_SHOULDER;
    case AKEYCODE_BUTTON_THUMBL:
      return X_INPUT_GAMEPAD_LEFT_THUMB;
    case AKEYCODE_BUTTON_THUMBR:
      return X_INPUT_GAMEPAD_RIGHT_THUMB;
    case AKEYCODE_BUTTON_START:
      return X_INPUT_GAMEPAD_START;
    case AKEYCODE_BUTTON_SELECT:
      return X_INPUT_GAMEPAD_BACK;
    case AKEYCODE_BUTTON_MODE:
      return X_INPUT_GAMEPAD_GUIDE;
    case AKEYCODE_DPAD_UP:
      return X_INPUT_GAMEPAD_DPAD_UP;
    case AKEYCODE_DPAD_DOWN:
      return X_INPUT_GAMEPAD_DPAD_DOWN;
    case AKEYCODE_DPAD_LEFT:
      return X_INPUT_GAMEPAD_DPAD_LEFT;
    case AKEYCODE_DPAD_RIGHT:
      return X_INPUT_GAMEPAD_DPAD_RIGHT;
    default:
      return 0;
  }
}

constexpr uint16_t kDpadMask = X_INPUT_GAMEPAD_DPAD_LEFT | X_INPUT_GAMEPAD_DPAD_RIGHT |
                               X_INPUT_GAMEPAD_DPAD_UP | X_INPUT_GAMEPAD_DPAD_DOWN;

}  // namespace

AndroidInputDriver::AndroidInputDriver(rex::ui::Window* window, size_t window_z_order)
    : InputDriver(window, window_z_order) {
  for (uint32_t player = 0; player < PadBank::kPlayers; ++player) {
    snapshots_[player].store(InputSnapshot{}, std::memory_order_relaxed);
    connected_[player].store(bank_.Connected(player), std::memory_order_relaxed);
  }
}

AndroidInputDriver::~AndroidInputDriver() {
  if (!jni_cached_ && !input_device_cls_) {
    return;
  }
  JNIEnv* env = rex::GetAndroidJniEnv();
  if (!env) {
    return;
  }
  if (vibrator_global_) {
    env->DeleteGlobalRef(vibrator_global_);
  }
  if (eff_cls_global_) {
    env->DeleteGlobalRef(eff_cls_global_);
  }
  if (input_device_cls_) {
    env->DeleteGlobalRef(input_device_cls_);
  }
}

X_STATUS AndroidInputDriver::Setup() {
  return X_STATUS_SUCCESS;
}

void AndroidInputDriver::OnWindowAvailable(rex::ui::Window* window) {
  // On Android the window is always an AndroidWindow; register so the app-glue
  // loop routes input events here.
  if (window) {
    static_cast<rex::ui::AndroidWindow*>(window)->SetAndroidInputSink(this);
  }
}

int32_t AndroidInputDriver::OnAndroidInputEvent(AInputEvent* event) {
  switch (AInputEvent_getType(event)) {
    case AINPUT_EVENT_TYPE_KEY:
      return HandleKey(event);
    case AINPUT_EVENT_TYPE_MOTION:
      return HandleMotion(event);
    default:
      return 0;
  }
}

int32_t AndroidInputDriver::HandleKey(AInputEvent* event) {
  int32_t source = AInputEvent_getSource(event);
  bool from_pad = (source & AINPUT_SOURCE_GAMEPAD) || (source & AINPUT_SOURCE_JOYSTICK) ||
                  (source & AINPUT_SOURCE_DPAD);
  if (!from_pad) {
    return 0;
  }
  int32_t action = AKeyEvent_getAction(event);
  if (action != AKEY_EVENT_ACTION_DOWN && action != AKEY_EVENT_ACTION_UP) {
    return 0;
  }
  bool down = (action == AKEY_EVENT_ACTION_DOWN);
  int32_t keycode = AKeyEvent_getKeyCode(event);

  // Some controllers deliver the analog triggers as L2/R2 button presses.
  const bool is_trigger = keycode == AKEYCODE_BUTTON_L2 || keycode == AKEYCODE_BUTTON_R2;
  const uint16_t bit = is_trigger ? 0 : KeycodeToButton(keycode);
  if (!is_trigger && !bit) {
    return 0;
  }

  uint32_t seated = PadSlots::kNoPlayer;
  {
    std::lock_guard<std::mutex> lock(bank_mutex_);
    // A press is a player using the controller; letting go is not.
    InputSnapshot* pad = PadForEvent(event, /*deliberate=*/down, &seated);
    if (pad) {
      if (keycode == AKEYCODE_BUTTON_L2) {
        pad->left_trigger = down ? 255 : 0;
      } else if (keycode == AKEYCODE_BUTTON_R2) {
        pad->right_trigger = down ? 255 : 0;
      } else if (down) {
        pad->buttons |= bit;
      } else {
        pad->buttons &= ~bit;
      }
      ++pad->packet_number;
      Publish();
    }
  }
  if (seated != PadSlots::kNoPlayer) {
    LogSeated(seated, AInputEvent_getDeviceId(event));
  }
  // Taken even when it is nobody's (a controller not seated): left to the
  // system, a B press would come back as Back.
  return 1;
}

int32_t AndroidInputDriver::HandleMotion(AInputEvent* event) {
  int32_t source = AInputEvent_getSource(event);
  if (!(source & AINPUT_SOURCE_JOYSTICK)) {
    return 0;
  }

  float lx = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_X, 0);
  float ly = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_Y, 0);
  float rx = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_Z, 0);
  float ry = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_RZ, 0);
  float lt = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_LTRIGGER, 0);
  float rt = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_RTRIGGER, 0);
  // Fall back to BRAKE/GAS, which some controllers use for the triggers.
  if (lt == 0.0f) {
    lt = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_BRAKE, 0);
  }
  if (rt == 0.0f) {
    rt = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_GAS, 0);
  }
  float hat_x = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_HAT_X, 0);
  float hat_y = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_HAT_Y, 0);

  // A stick, a trigger or the d-pad pushed well off its rest is a player using
  // the controller; a stick's noise at rest is not.
  const bool deliberate = IsDeliberatePush(lx) || IsDeliberatePush(ly) || IsDeliberatePush(rx) ||
                          IsDeliberatePush(ry) || IsDeliberatePush(lt) || IsDeliberatePush(rt) ||
                          IsDeliberatePush(hat_x) || IsDeliberatePush(hat_y);

  uint32_t seated = PadSlots::kNoPlayer;
  {
    std::lock_guard<std::mutex> lock(bank_mutex_);
    InputSnapshot* pad = PadForEvent(event, deliberate, &seated);
    if (pad) {
      pad->thumb_lx = StickToAxis(lx);
      pad->thumb_ly = StickToAxis(-ly);  // Android Y is down-positive; XInput is up-positive.
      pad->thumb_rx = StickToAxis(rx);
      pad->thumb_ry = StickToAxis(-ry);
      pad->left_trigger = TriggerToByte(lt);
      pad->right_trigger = TriggerToByte(rt);
      // D-pad reported as a hat axis (controllers that send it as keys go
      // through HandleKey instead).
      pad->buttons &= ~kDpadMask;
      if (hat_x < -0.5f) {
        pad->buttons |= X_INPUT_GAMEPAD_DPAD_LEFT;
      } else if (hat_x > 0.5f) {
        pad->buttons |= X_INPUT_GAMEPAD_DPAD_RIGHT;
      }
      if (hat_y < -0.5f) {
        pad->buttons |= X_INPUT_GAMEPAD_DPAD_UP;
      } else if (hat_y > 0.5f) {
        pad->buttons |= X_INPUT_GAMEPAD_DPAD_DOWN;
      }
      ++pad->packet_number;
      Publish();
    }
  }
  if (seated != PadSlots::kNoPlayer) {
    LogSeated(seated, AInputEvent_getDeviceId(event));
  }
  return 1;
}

InputSnapshot* AndroidInputDriver::PadForEvent(AInputEvent* event, bool deliberate,
                                               uint32_t* seated) {
  if (bank_.SetPerController(REXCVAR_GET(input_player_per_controller))) {
    Publish();
  }
  return bank_.PadFor(AInputEvent_getDeviceId(event),
                      IsControllerSource(AInputEvent_getSource(event)), deliberate, seated);
}

void AndroidInputDriver::Publish() {
  for (uint32_t player = 0; player < PadBank::kPlayers; ++player) {
    snapshots_[player].store(bank_.pad(player), std::memory_order_release);
    connected_[player].store(bank_.Connected(player), std::memory_order_release);
  }
}

void AndroidInputDriver::TendSeats() {
  const uint64_t now = NowMs();
  uint64_t due = next_tend_ms_.load(std::memory_order_relaxed);
  if (now < due ||
      !next_tend_ms_.compare_exchange_strong(due, now + 1000, std::memory_order_relaxed)) {
    return;
  }

  int32_t devices[PadBank::kPlayers] = {};
  {
    std::lock_guard<std::mutex> lock(bank_mutex_);
    // The setting may have been changed with no controller touched since.
    if (bank_.SetPerController(REXCVAR_GET(input_player_per_controller))) {
      Publish();
    }
    for (uint32_t player = 0; player < PadBank::kPlayers; ++player) {
      devices[player] = bank_.DeviceOf(player);
    }
  }
  for (uint32_t player = 0; player < PadBank::kPlayers; ++player) {
    const int32_t device = devices[player];
    // Asked outside the lock: it is a call into Java.
    if (device == 0 || DeviceIsThere(device)) {
      continue;
    }
    bool gone = false;
    {
      std::lock_guard<std::mutex> lock(bank_mutex_);
      gone = bank_.Forget(device) != PadSlots::kNoPlayer;
      if (gone) {
        Publish();
      }
    }
    if (gone) {
      REXLOG_INFO("GEPAD player {}'s controller is gone (device {}): the seat is free", player + 1,
                  device);
    }
  }
}

bool AndroidInputDriver::CacheDeviceJni(JNIEnv* env) {
  std::call_once(device_jni_once_, [this, env] {
    if (env->PushLocalFrame(4) != 0) {
      return;
    }
    jclass local = env->FindClass("android/view/InputDevice");
    if (local && !env->ExceptionCheck()) {
      input_device_cls_ = static_cast<jclass>(env->NewGlobalRef(local));
      m_get_device_ = env->GetStaticMethodID(input_device_cls_, "getDevice",
                                             "(I)Landroid/view/InputDevice;");
      m_get_name_ = env->GetMethodID(input_device_cls_, "getName", "()Ljava/lang/String;");
    }
    if (env->ExceptionCheck()) {
      env->ExceptionClear();
    }
    env->PopLocalFrame(nullptr);
  });
  return input_device_cls_ && m_get_device_ && m_get_name_;
}

bool AndroidInputDriver::DeviceIsThere(int32_t device_id) {
  JNIEnv* env = rex::GetAndroidJniEnv();
  if (!env || !CacheDeviceJni(env) || env->PushLocalFrame(4) != 0) {
    return true;  // cannot tell: leave the controller its seat
  }
  jobject device = env->CallStaticObjectMethod(input_device_cls_, m_get_device_,
                                               static_cast<jint>(device_id));
  bool there = device != nullptr;
  if (env->ExceptionCheck()) {
    env->ExceptionClear();
    there = true;
  }
  env->PopLocalFrame(nullptr);
  return there;
}

std::string AndroidInputDriver::DeviceName(int32_t device_id) {
  std::string name = "?";
  JNIEnv* env = rex::GetAndroidJniEnv();
  if (!env || !CacheDeviceJni(env) || env->PushLocalFrame(4) != 0) {
    return name;
  }
  jobject device = env->CallStaticObjectMethod(input_device_cls_, m_get_device_,
                                               static_cast<jint>(device_id));
  if (device && !env->ExceptionCheck()) {
    jstring text = static_cast<jstring>(env->CallObjectMethod(device, m_get_name_));
    if (text && !env->ExceptionCheck()) {
      if (const char* chars = env->GetStringUTFChars(text, nullptr)) {
        name = chars;
        env->ReleaseStringUTFChars(text, chars);
      }
    }
  }
  if (env->ExceptionCheck()) {
    env->ExceptionClear();
  }
  env->PopLocalFrame(nullptr);
  return name;
}

void AndroidInputDriver::LogSeated(uint32_t player, int32_t device_id) {
  REXLOG_INFO("GEPAD player {} is the controller \"{}\" (device {})", player + 1,
              DeviceName(device_id), device_id);
}

X_RESULT AndroidInputDriver::GetCapabilities(uint32_t user_index, uint32_t flags,
                                             X_INPUT_CAPABILITIES* out_caps) {
  (void)flags;
  if (user_index >= PadBank::kPlayers ||
      !connected_[user_index].load(std::memory_order_acquire)) {
    return X_ERROR_DEVICE_NOT_CONNECTED;
  }
  if (out_caps) {
    std::memset(out_caps, 0, sizeof(*out_caps));
    out_caps->type = 0x01;      // XINPUT_DEVTYPE_GAMEPAD
    out_caps->sub_type = 0x01;  // XINPUT_DEVSUBTYPE_GAMEPAD
    out_caps->gamepad.buttons = 0xFFFF;
    out_caps->gamepad.left_trigger = 0xFF;
    out_caps->gamepad.right_trigger = 0xFF;
    out_caps->gamepad.thumb_lx = static_cast<int16_t>(0x7FFF);
    out_caps->gamepad.thumb_ly = static_cast<int16_t>(0x7FFF);
    out_caps->gamepad.thumb_rx = static_cast<int16_t>(0x7FFF);
    out_caps->gamepad.thumb_ry = static_cast<int16_t>(0x7FFF);
  }
  return X_ERROR_SUCCESS;
}

X_RESULT AndroidInputDriver::GetState(uint32_t user_index, X_INPUT_STATE* out_state) {
  if (user_index >= PadBank::kPlayers) {
    return X_ERROR_DEVICE_NOT_CONNECTED;
  }
  if (user_index == 0) {
    // Player 1 is polled every frame, whoever else is playing.
    TendSeats();
  }
  // Report user 0 always connected (like the NOP driver) so the guest doesn't
  // stall waiting for a controller; state is idle until events arrive. The
  // other three are connected while a controller has their seat.
  if (!connected_[user_index].load(std::memory_order_acquire)) {
    return X_ERROR_DEVICE_NOT_CONNECTED;
  }
  if (out_state) {
    // Lock-free acquire load: pairs with the release stores in Publish().
    // On AArch64 this compiles to a single LDXP (or LDP with a DMB barrier).
    InputSnapshot s = snapshots_[user_index].load(std::memory_order_acquire);
    out_state->packet_number = s.packet_number;
    out_state->gamepad.buttons = s.buttons;
    out_state->gamepad.left_trigger = s.left_trigger;
    out_state->gamepad.right_trigger = s.right_trigger;
    out_state->gamepad.thumb_lx = s.thumb_lx;
    out_state->gamepad.thumb_ly = s.thumb_ly;
    out_state->gamepad.thumb_rx = s.thumb_rx;
    out_state->gamepad.thumb_ry = s.thumb_ry;
  }
  return X_ERROR_SUCCESS;
}

void AndroidInputDriver::Vibrate(uint16_t left_motor, uint16_t right_motor) {
  JNIEnv* env = rex::GetAndroidJniEnv();
  jobject activity = rex::GetAndroidActivity();
  if (!env || !activity) {
    return;
  }

  // Cache all stable JNI handles on first call: class/method lookups are
  // expensive; caching drops per-call JNI overhead from ~8 lookups to ~2 calls.
  if (!jni_cached_) {
    jni_cached_ = true;  // set unconditionally so failures don't cause retry loops
    if (env->PushLocalFrame(8) == 0) {
      jclass act_cls = env->GetObjectClass(activity);
      jmethodID m_get_service =
          act_cls ? env->GetMethodID(act_cls, "getSystemService",
                                     "(Ljava/lang/String;)Ljava/lang/Object;")
                  : nullptr;
      jstring svc_str = env->NewStringUTF("vibrator");
      jobject vib_local = (m_get_service && svc_str && !env->ExceptionCheck())
                              ? env->CallObjectMethod(activity, m_get_service, svc_str)
                              : nullptr;
      if (vib_local && !env->ExceptionCheck()) {
        vibrator_global_ = env->NewGlobalRef(vib_local);
        jclass vib_cls = env->GetObjectClass(vib_local);
        if (vib_cls) {
          m_cancel_ = env->GetMethodID(vib_cls, "cancel", "()V");
          m_vibrate_ =
              env->GetMethodID(vib_cls, "vibrate", "(Landroid/os/VibrationEffect;)V");
        }
      }
      jclass eff_local = env->FindClass("android/os/VibrationEffect");
      if (eff_local && !env->ExceptionCheck()) {
        eff_cls_global_ = static_cast<jclass>(env->NewGlobalRef(eff_local));
        m_create_oneshot_ = env->GetStaticMethodID(eff_cls_global_, "createOneShot",
                                                   "(JI)Landroid/os/VibrationEffect;");
      }
      if (env->ExceptionCheck()) {
        env->ExceptionClear();
      }
      env->PopLocalFrame(nullptr);
    }
  }

  if (!vibrator_global_) {
    return;
  }
  if (env->PushLocalFrame(4) != 0) {
    return;
  }

  uint16_t magnitude = left_motor > right_motor ? left_motor : right_motor;
  if (magnitude == 0) {
    if (m_cancel_) {
      env->CallVoidMethod(vibrator_global_, m_cancel_);
    }
  } else if (eff_cls_global_ && m_create_oneshot_ && m_vibrate_) {
    // VibrationEffect.createOneShot(120ms, amplitude 1..255)  then v.vibrate(e).
    // (minSdk 29, so VibrationEffect is always available.)
    jint amplitude = 1 + (static_cast<int>(magnitude) * 254) / 65535;
    jobject effect = env->CallStaticObjectMethod(eff_cls_global_, m_create_oneshot_,
                                                static_cast<jlong>(120), amplitude);
    if (effect && !env->ExceptionCheck()) {
      env->CallVoidMethod(vibrator_global_, m_vibrate_, effect);
    }
  }

  if (env->ExceptionCheck()) {
    env->ExceptionClear();
  }
  env->PopLocalFrame(nullptr);
}

X_RESULT AndroidInputDriver::SetState(uint32_t user_index, X_INPUT_VIBRATION* vibration) {
  if (user_index >= PadBank::kPlayers ||
      !connected_[user_index].load(std::memory_order_acquire)) {
    return X_ERROR_DEVICE_NOT_CONNECTED;
  }
  if (user_index != 0) {
    // The one motor this driver can reach is the device's own, which is not
    // in this player's hands: a hit on player 2 must not shake player 1.
    return X_ERROR_SUCCESS;
  }
  // Map the XInput motor speeds onto a short device-vibrator pulse. Continuous
  // XInput rumble doesn't map perfectly to Android's one-shot effects; this is a
  // best-effort pulse whose amplitude tracks the stronger motor.
  if (vibration) {
    Vibrate(vibration->left_motor_speed, vibration->right_motor_speed);
  }
  return X_ERROR_SUCCESS;
}

X_RESULT AndroidInputDriver::GetKeystroke(uint32_t user_index, uint32_t flags,
                                          X_INPUT_KEYSTROKE* out_keystroke) {
  (void)flags;
  (void)out_keystroke;
  if (user_index >= PadBank::kPlayers ||
      !connected_[user_index].load(std::memory_order_acquire)) {
    return X_ERROR_DEVICE_NOT_CONNECTED;
  }
  return X_ERROR_EMPTY;
}

}  // namespace rex::input::android
