/**
 ******************************************************************************
 * Xenia : Xbox 360 Emulator Research Project                                 *
 ******************************************************************************
 * Copyright 2022 Ben Vanik. All rights reserved.                             *
 * Released under the BSD license - see LICENSE in the root for more details. *
 ******************************************************************************
 *
 * @modified    Tom Clay, 2026 - Adapted for ReXGlue runtime
 * @modified    Android backend, 2026
 */

#include <android/input.h>

#include <rex/ui/window_android.h>

#include <android/native_window.h>
#include <dlfcn.h>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/platform.h>
#include <rex/ui/android_back.h>
#include <rex/ui/surface_android.h>
#include <rex/ui/windowed_app_context_android.h>

REXCVAR_DEFINE_INT32(android_refresh_hz, 0, "Display",
                     "Android: ask the system to run the screen at this refresh rate while the "
                     "game is shown (0 = leave it to the system). Needs Android 11 or later")
    .range(0, 480)
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

namespace rex {
namespace ui {

namespace {

// Asks Android for a refresh rate for this window's surface. The system treats
// it as a strong hint: a 120 Hz screen showing a 60 fps game can drop to 60 Hz,
// which costs less power and heat. ANativeWindow_setFrameRate arrived in
// Android 11 (API 30) and the app supports Android 10, so the function is
// looked up at run time instead of linked.
void RequestRefreshRate(ANativeWindow* window) {
  const int32_t hz = REXCVAR_GET(android_refresh_hz);
  if (hz <= 0) {
    return;
  }
  const int api = rex::GetAndroidApiLevel();
  if (api < 30) {
    REXLOG_INFO("GEDISPLAY refresh request skipped: needs Android 11 (api={})", api);
    return;
  }
  using SetFrameRateFn = int32_t (*)(ANativeWindow*, float, int8_t);
  static SetFrameRateFn set_frame_rate = [] {
    void* lib = dlopen("libandroid.so", RTLD_NOW);
    return lib ? reinterpret_cast<SetFrameRateFn>(dlsym(lib, "ANativeWindow_setFrameRate"))
               : nullptr;
  }();
  if (!set_frame_rate) {
    REXLOG_WARN("GEDISPLAY refresh request hz={} unavailable: symbol not found", hz);
    return;
  }
  // 1 = ANATIVEWINDOW_FRAME_RATE_COMPATIBILITY_FIXED_SOURCE: content with its own
  // fixed rate, so the system should prefer a matching (or multiple) refresh rate.
  const int32_t rc = set_frame_rate(window, static_cast<float>(hz), 1);
  REXLOG_INFO("GEDISPLAY refresh request hz={} result={}", hz, rc);
}

}  // namespace

std::unique_ptr<Window> Window::Create(WindowedAppContext& app_context,
                                       const std::string_view title,
                                       uint32_t desired_logical_width,
                                       uint32_t desired_logical_height) {
  return std::make_unique<AndroidWindow>(app_context, title, desired_logical_width,
                                         desired_logical_height);
}

AndroidWindow::AndroidWindow(WindowedAppContext& app_context, const std::string_view title,
                             uint32_t desired_logical_width, uint32_t desired_logical_height)
    : super(app_context, title, desired_logical_width, desired_logical_height) {
  // On Android the context is always an AndroidWindowedAppContext (created by
  // the android_main entry point). Register so the app-glue loop can deliver the
  // native window + input here.
  static_cast<AndroidWindowedAppContext&>(app_context).RegisterWindow(this);
}

AndroidWindow::~AndroidWindow() {
  static_cast<AndroidWindowedAppContext&>(app_context()).UnregisterWindow(this);
  EnterDestructor();
}

void AndroidWindow::SetNativeWindow(ANativeWindow* native_window) {
  if (native_window == native_window_) {
    return;
  }
  WindowDestructionReceiver receiver(this);
  if (!native_window) {
    // Detach: drop the presenter surface before the OS frees the ANativeWindow.
    OnSurfaceChanged(false);
    native_window_ = nullptr;
    return;
  }
  native_window_ = native_window;
  RequestRefreshRate(native_window_);
  // Report the physical size first so the swapchain is created at the right
  // extent, then connect the surface (CreateSurfaceImpl uses native_window_),
  // then mark focused.
  uint32_t width = static_cast<uint32_t>(ANativeWindow_getWidth(native_window_));
  uint32_t height = static_cast<uint32_t>(ANativeWindow_getHeight(native_window_));
  OnActualSizeUpdate(width, height, receiver);
  if (receiver.IsWindowDestroyed()) {
    return;
  }
  OnSurfaceChanged(true);
  if (receiver.IsWindowDestroyed()) {
    return;
  }
  // A surface that has come back (the app returning to the front) is empty,
  // and Android sends nothing like the "expose" other systems send to say so.
  // Usually the guest's next frame asks for the paint that fills it. A guest
  // that is standing still (a paused game) produces no next frame, and the UI
  // drawn over it only asks for its next paint from inside a paint, so without
  // this the screen stayed black until the game ran again.
  // Not for the first surface of all: painting before the guest has produced
  // a picture stalls its first present (see paint_pending_).
  if (painted_once_) {
    RequestPaint();
  }
  OnFocusUpdate(true, receiver);
}

void AndroidWindow::OnAndroidResized() {
  if (!native_window_) {
    return;
  }
  WindowDestructionReceiver receiver(this);
  uint32_t width = static_cast<uint32_t>(ANativeWindow_getWidth(native_window_));
  uint32_t height = static_cast<uint32_t>(ANativeWindow_getHeight(native_window_));
  OnActualSizeUpdate(width, height, receiver);
}

void AndroidWindow::OnAndroidFocusChanged(bool focused) {
  WindowDestructionReceiver receiver(this);
  OnFocusUpdate(focused, receiver);
}

bool AndroidWindow::OnAndroidTouchEvent(AInputEvent* event) {
  if (!event || AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION ||
      !(AInputEvent_getSource(event) & AINPUT_SOURCE_TOUCHSCREEN)) {
    return false;
  }

  const int32_t raw_action = AMotionEvent_getAction(event);
  const int32_t action = raw_action & AMOTION_EVENT_ACTION_MASK;
  const size_t action_index =
      static_cast<size_t>((raw_action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
                          AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT);

  // One TouchEvent per pointer for a move (the whole batch travels in a single
  // motion event), one for the pointer named by the action otherwise.
  auto dispatch = [this, event](size_t index, TouchEvent::Action touch_action) {
    WindowDestructionReceiver receiver(this);
    TouchEvent e(this, static_cast<uint32_t>(AMotionEvent_getPointerId(event, index)),
                 touch_action, AMotionEvent_getX(event, index), AMotionEvent_getY(event, index));
    OnTouchEvent(e, receiver);
    return !receiver.IsWindowDestroyed();
  };

  switch (action) {
    case AMOTION_EVENT_ACTION_DOWN:
    case AMOTION_EVENT_ACTION_POINTER_DOWN:
      dispatch(action_index, TouchEvent::Action::kDown);
      return true;
    case AMOTION_EVENT_ACTION_UP:
    case AMOTION_EVENT_ACTION_POINTER_UP:
      dispatch(action_index, TouchEvent::Action::kUp);
      return true;
    case AMOTION_EVENT_ACTION_CANCEL:
      dispatch(action_index, TouchEvent::Action::kCancel);
      return true;
    case AMOTION_EVENT_ACTION_MOVE: {
      const size_t count = AMotionEvent_getPointerCount(event);
      for (size_t i = 0; i < count; ++i) {
        if (!dispatch(i, TouchEvent::Action::kMove)) {
          break;  // the window went away mid-dispatch
        }
      }
      return true;
    }
    default:
      return false;
  }
}

static_assert(kAndroidEventTypeKey == AINPUT_EVENT_TYPE_KEY);
static_assert(kAndroidKeyCodeBack == AKEYCODE_BACK);
static_assert((AINPUT_SOURCE_GAMEPAD & kAndroidSourceGamepadBit) != 0);
static_assert((AINPUT_SOURCE_DPAD & kAndroidSourceDpadBit) != 0);
static_assert(kAndroidSourceClassJoystick == AINPUT_SOURCE_CLASS_JOYSTICK);

bool AndroidWindow::OnAndroidBackKey(AInputEvent* event) {
  if (!event || AInputEvent_getType(event) != AINPUT_EVENT_TYPE_KEY) {
    return false;
  }
  if (!IsSystemBackKey(AINPUT_EVENT_TYPE_KEY, AKeyEvent_getKeyCode(event),
                       AInputEvent_getSource(event))) {
    return false;
  }
  // The press is taken on the way down as well, so Android never acts on it.
  // It counts when it is released, and not if the system cancelled it (a
  // swipe that was abandoned half way).
  if (AKeyEvent_getAction(event) != AKEY_EVENT_ACTION_UP ||
      (AKeyEvent_getFlags(event) & AKEY_EVENT_FLAG_CANCELED)) {
    return true;
  }
  REXLOG_INFO("GEINPUT system Back -> Escape");
  WindowDestructionReceiver receiver(this);
  KeyEvent down(this, VirtualKey::kEscape, 1, false, false, false, false, false);
  OnKeyDown(down, receiver);
  if (receiver.IsWindowDestroyed()) {
    return true;
  }
  KeyEvent up(this, VirtualKey::kEscape, 1, true, false, false, false, false);
  OnKeyUp(up, receiver);
  return true;
}

bool AndroidWindow::OpenImpl() {
  // The native window is owned by the activity and arrives asynchronously via
  // APP_CMD_INIT_WINDOW (SetNativeWindow). Opening just marks us ready; the
  // surface is connected once the ANativeWindow is delivered.
  return true;
}

void AndroidWindow::RequestCloseImpl() {
  // Phase 2: route through the activity lifecycle (ANativeActivity_finish).
}

std::unique_ptr<Surface> AndroidWindow::CreateSurfaceImpl(Surface::TypeFlags allowed_types) {
  if (!native_window_ ||
      !(allowed_types & Surface::kTypeFlag_AndroidNativeWindow)) {
    return nullptr;
  }
  return std::make_unique<AndroidNativeWindowSurface>(native_window_);
}

// GE diagnostics: how often paints are actually REQUESTED (and the UI loop
// woken) -- read together with the presenter's paint counters to tell "requests
// arrive slower than expected" apart from "the loop paints slower than
// requested". Same extern "C" export pattern as the presenter counters.
static std::atomic<uint64_t> ge_paint_request_count{0};
extern "C" uint64_t rex_ge_paint_request_count() {
  return ge_paint_request_count.load(std::memory_order_relaxed);
}

// Defined in presenter.cpp: a delivered guest frame sits unconsumed in the
// mailbox. Only those paints are urgent; UI-only repaint requests (ImGui
// overlays re-arm one after every paint) must stay paced by the loop's poll
// timeout or the loop spins at max paint rate (~220/s measured).
extern "C" bool rex_ge_guest_frame_waiting();

void AndroidWindow::RequestPaintImpl() {
  // Called from any thread (the presenter requests a paint after the guest
  // produces a frame). Flag it; the UI loop drives the actual OnPaint/present
  // via PaintFromUiThreadIfRequested().
  paint_pending_.store(true, std::memory_order_release);
  ge_paint_request_count.fetch_add(1, std::memory_order_relaxed);
  // Wake the UI loop NOW for guest frames instead of letting them sit pending
  // for the rest of the loop's frame-paced ALooper_pollOnce(16ms) timeout.
  // Without the wake the loop serialized to (up-to-16ms sleep + paint) per
  // frame, capping displayed fps at ~48 while the guest produced 60 (measured
  // on the Ayn Thor: GESHOWN shown/s=48 drop/s=11 paint=4.4ms). UI-only
  // repaints deliberately do NOT wake -- the 16ms timeout paces them.
  if (rex_ge_guest_frame_waiting()) {
    static_cast<AndroidWindowedAppContext&>(app_context()).WakeUILoop();
  }
}

// Android has no native menu bar; the in-app ImGui menus handle UI. Provide a
// trivial concrete MenuItem so the SDK links (mirrors GTKMenuItem / Win32MenuItem).
namespace {
class AndroidMenuItem final : public MenuItem {
 public:
  AndroidMenuItem(Type type, const std::string& text, const std::string& hotkey,
                  std::function<void()> callback)
      : MenuItem(type, text, hotkey, std::move(callback)) {}
};
}  // namespace

std::unique_ptr<MenuItem> MenuItem::Create(Type type, const std::string& text,
                                           const std::string& hotkey,
                                           std::function<void()> callback) {
  return std::make_unique<AndroidMenuItem>(type, text, hotkey, std::move(callback));
}

}  // namespace ui
}  // namespace rex
