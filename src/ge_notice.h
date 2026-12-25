// ge - ReXGlue Recompiled Project
//
// A line put up over the game for a few seconds, on a plain slip of the
// dossier's card (no coloured tag or edge: the owner asked for it off): for something the game has done by itself and the player should know
// (it has gone back to the smaller resolution because the device ran hot).
//
// Its drawing exists only while there is a line to show. Anything registered
// to draw over the game changes how frames reach the screen (see
// UpdateOverlayRegistration in ge_app.h), so it is not left standing by.

#pragma once

#include <functional>
#include <string>

#include <rex/ui/imgui_dialog.h>

namespace ge::notice {

// Puts a notice up: a short heading and one line under it. Any thread.
// A newer notice takes the place of an older one. Both are written like the
// menu's rows -- capitals, digits and spaces, no punctuation -- so they are set
// in the menu's display font (anything else falls back to the typewriter).
void Show(std::string heading, std::string line);

// Whether there is a line to draw now.
bool Showing();

// While the menu is open the notice is drawn as one line in the strip under
// the menu's rows, where the menu's own short messages go, so that it covers
// no row, title or button hint. Any thread.
void SetMenuOpen(bool open);

// Called when a line is put up (on the thread that put it up) and when it has
// gone (while drawing): the app puts the drawing up and takes it down, on its
// own thread between frames. Set once, before the first Show.
void SetChangeHandler(std::function<void()> changed);

}  // namespace ge::notice

namespace ge {

class NoticeDialog final : public rex::ui::ImGuiDialog {
 public:
  explicit NoticeDialog(rex::ui::ImGuiDrawer* drawer);

 protected:
  void OnDraw(ImGuiIO& io) override;

 private:
  bool told_gone_ = false;
};

}  // namespace ge
