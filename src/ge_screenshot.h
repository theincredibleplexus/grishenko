// ge - ReXGlue Recompiled Project
//
// The menu's SAVE A SCREENSHOT row: the game's picture as it stands (without
// the menu drawn over it), written as a PNG, with a notice to say where.
#pragma once

#include <filesystem>

namespace rex::ui {
class Presenter;
}

namespace ge::screenshot {

// Takes the picture now and writes it in the background. `folder` is where it
// is written; on Android it then goes into the device's Pictures, where the
// gallery shows it. One at a time: a second request while one is being written
// is dropped. Call on the UI thread.
void Take(rex::ui::Presenter* presenter, std::filesystem::path folder);

}  // namespace ge::screenshot
