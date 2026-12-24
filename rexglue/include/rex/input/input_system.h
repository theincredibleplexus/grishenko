#pragma once
/**
 ******************************************************************************
 * Xenia : Xbox 360 Emulator Research Project                                 *
 ******************************************************************************
 * Copyright 2013 Ben Vanik. All rights reserved.                             *
 * Released under the BSD license - see LICENSE in the root for more details. *
 ******************************************************************************
 *
 * @modified    Tom Clay, 2026 - Adapted for ReXGlue runtime
 */

#include <memory>
#include <vector>

#include <rex/input/input.h>
#include <rex/input/input_driver.h>
#include <rex/system/interfaces/input.h>

namespace rex::ui {
class Window;
}

namespace rex::input {

// Test/benchmark hook: called at the end of every InputSystem::GetState with
// the real merged state (zeroed if no device produced one). The callback may
// record the state and/or overwrite it; returning true means "state was
// replaced" and forces X_ERROR_SUCCESS even with no device connected (replay
// on a pad-less device). Null by default; set from the game at startup.
using GetStateOverride = bool (*)(uint32_t user_index, X_INPUT_STATE* state);
void SetGetStateOverride(GetStateOverride fn);

// Called with every rumble request before a controller gets it, on the
// thread that asked. It is handed a copy to change as it likes (turn it down,
// turn it off); what the caller holds is left alone. Returning true means the
// game has made the rumble itself, by some means of its own: the controllers
// are then not asked, and the request counts as done. Null by default; set
// from the game at startup.
using VibrationFilter = bool (*)(uint32_t user_index, X_INPUT_VIBRATION* vibration);
void SetVibrationFilter(VibrationFilter fn);

class InputSystem : public system::IInputSystem {
 public:
  explicit InputSystem(rex::ui::Window* window);
  ~InputSystem() override;

  rex::ui::Window* window() const { return window_; }

  X_STATUS Setup() override;
  void Shutdown() override;

  void AddDriver(std::unique_ptr<InputDriver> driver);
  void AttachWindow(rex::ui::Window* window);
  void SetActiveCallback(std::function<bool()> callback);

  X_RESULT GetCapabilities(uint32_t user_index, uint32_t flags, X_INPUT_CAPABILITIES* out_caps);
  X_RESULT GetState(uint32_t user_index, X_INPUT_STATE* out_state);
  X_RESULT SetState(uint32_t user_index, X_INPUT_VIBRATION* vibration);
  X_RESULT GetKeystroke(uint32_t user_index, uint32_t flags, X_INPUT_KEYSTROKE* out_keystroke);

 private:
  rex::ui::Window* window_ = nullptr;

  std::vector<std::unique_ptr<InputDriver>> drivers_;
};

/// Create a default InputSystem with SDL + NOP drivers.
/// In tool mode, only the NOP driver is added.
std::unique_ptr<InputSystem> CreateDefaultInputSystem(bool tool_mode);

}  // namespace rex::input
