#pragma once
/**
 ******************************************************************************
 * ReXGlue runtime - Android gamepad input driver
 ******************************************************************************
 * @author  Android backend, 2026
 *
 * Maps NDK gamepad events (delivered via the NativeActivity input queue and
 * forwarded by AndroidWindowedAppContext) into the Xbox 360 controller state the
 * guest polls through XInput. Mirrors the SDL/MnK drivers but is event-driven:
 * the app-glue loop pushes events through the AndroidInputSink interface; the
 * guest polls a snapshot lock-free via GetState (acquire load; UI thread writes
 * via release store after each event).
 *
 * Every controller plays player 1 unless input_player_per_controller is on;
 * then each controller that is used gets a player of its own, up to four (see
 * rex/input/pad_slots.h and pad_bank.h for the rules).
 */

#include <atomic>
#include <cstdint>
#include <jni.h>
#include <mutex>
#include <string>

#include <rex/input/input_driver.h>
#include <rex/input/pad_bank.h>
#include <rex/ui/android_input_sink.h>

namespace rex::input::android {

// Snapshot of XInput controller state published atomically by the UI thread.
// 16 bytes, so std::atomic<InputSnapshot> is lock-free on AArch64 (LDXP/STXP).
using InputSnapshot = rex::input::PadState;

class AndroidInputDriver final : public InputDriver, public rex::ui::AndroidInputSink {
 public:
  explicit AndroidInputDriver(rex::ui::Window* window, size_t window_z_order);
  ~AndroidInputDriver() override;

  X_STATUS Setup() override;

  X_RESULT GetCapabilities(uint32_t user_index, uint32_t flags,
                           X_INPUT_CAPABILITIES* out_caps) override;
  X_RESULT GetState(uint32_t user_index, X_INPUT_STATE* out_state) override;
  X_RESULT SetState(uint32_t user_index, X_INPUT_VIBRATION* vibration) override;
  X_RESULT GetKeystroke(uint32_t user_index, uint32_t flags,
                        X_INPUT_KEYSTROKE* out_keystroke) override;

  void OnWindowAvailable(rex::ui::Window* window) override;

  // AndroidInputSink - called on the UI thread from the app-glue loop.
  int32_t OnAndroidInputEvent(AInputEvent* event) override;

 private:
  int32_t HandleKey(AInputEvent* event);
  int32_t HandleMotion(AInputEvent* event);
  // Drives the device vibrator via JNI from XInput motor speeds (best-effort).
  void Vibrate(uint16_t left_motor, uint16_t right_motor);

  // The pad this event writes to, or nullptr if it is nobody's. Under
  // bank_mutex_. `deliberate`: a button pressed or a stick pushed, see
  // pad_slots.h. `seated` is set to the player the event's device was given a
  // seat as by this call, or to PadSlots::kNoPlayer.
  InputSnapshot* PadForEvent(AInputEvent* event, bool deliberate, uint32_t* seated);
  // Copies what the bank holds to where GetState reads it. Under bank_mutex_.
  void Publish();
  // About once a second, from whichever thread polls player 1: follows the
  // setting if it changed, and lets go of the pad of a controller that is no
  // longer there (nothing else says so: no event arrives for it).
  void TendSeats();
  // InputDevice.getDevice(id): false once the system no longer has it. True
  // when that cannot be found out.
  bool DeviceIsThere(int32_t device_id);
  // The device's name for the log, or "?".
  std::string DeviceName(int32_t device_id);
  bool CacheDeviceJni(JNIEnv* env);
  void LogSeated(uint32_t player, int32_t device_id);

  // Writer side: the four pads and who sits where. Events (UI thread) and
  // TendSeats (a guest thread) both change it, under this mutex.
  std::mutex bank_mutex_;
  rex::input::PadBank bank_;

  // Published by Publish() after every change; read lock-free by GetState and
  // the other calls the guest makes.
  std::atomic<InputSnapshot> snapshots_[rex::input::PadBank::kPlayers];
  std::atomic<bool> connected_[rex::input::PadBank::kPlayers];
  std::atomic<uint64_t> next_tend_ms_{0};

  // JNI handles for android.view.InputDevice, cached on first use.
  std::once_flag device_jni_once_;
  jclass input_device_cls_ = nullptr;  // NewGlobalRef
  jmethodID m_get_device_ = nullptr;
  jmethodID m_get_name_ = nullptr;

  // JNI handles cached on the first Vibrate() call (guest thread, single
  // caller).  Global refs kept for process lifetime; released in destructor.
  bool jni_cached_ = false;
  jobject vibrator_global_ = nullptr;    // NewGlobalRef
  jmethodID m_cancel_ = nullptr;
  jclass eff_cls_global_ = nullptr;      // NewGlobalRef
  jmethodID m_create_oneshot_ = nullptr;
  jmethodID m_vibrate_ = nullptr;
};

}  // namespace rex::input::android
