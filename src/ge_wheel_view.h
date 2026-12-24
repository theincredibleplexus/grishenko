// ge - ReXGlue Recompiled Project
//
// Draws the weapon wheel (ge_wheel.h) over the game, in the dossier's style:
// the carried weapons round a ring of card, the one pointed at lifted and
// edged in red, its name on the seal in the middle.
//
// It exists only while the wheel is open. Anything registered to draw over
// the game changes how frames reach the screen (see UpdateOverlayRegistration
// in ge_app.h), so it is not left standing by.

#pragma once

#include <rex/ui/imgui_dialog.h>

namespace ge {

class WheelDialog final : public rex::ui::ImGuiDialog {
 public:
  explicit WheelDialog(rex::ui::ImGuiDrawer* drawer);

 protected:
  void OnDraw(ImGuiIO& io) override;
};

}  // namespace ge
