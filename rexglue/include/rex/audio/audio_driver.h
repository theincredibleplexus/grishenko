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

#pragma once

#include <rex/kernel.h>
#include <rex/memory.h>

namespace rex::audio {

class AudioDriver {
 public:
  explicit AudioDriver(memory::Memory* memory);
  virtual ~AudioDriver();

  virtual void SubmitFrame(uint32_t samples_ptr) = 0;

  // Stops playing where it is (true), or carries on from there (false). For a
  // paused game. A held driver plays silence, takes nothing from its queue
  // and asks the guest for nothing more, so no sound is lost while held and
  // none is played late afterwards. Called from any thread.
  virtual void SetHeld(bool held) { (void)held; }

  // Lets the sound device rest (true), or takes it up again (false). For a
  // held game that is also out of sight: a held driver still plays silence,
  // which keeps the device and the thread that feeds it running, hundreds of
  // times a second, for as long as the game is away. Asleep, the device is
  // not fed at all. Only asked of a driver that is held, and undone before
  // the hold is. Called from any thread.
  virtual void SetAsleep(bool asleep) { (void)asleep; }

 protected:
  inline uint8_t* TranslatePhysical(uint32_t guest_address) const {
    return memory_->TranslatePhysical(guest_address);
  }

  memory::Memory* memory_ = nullptr;
};

}  // namespace rex::audio
