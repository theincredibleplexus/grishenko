// ge - ReXGlue Recompiled Project
//
// The game asking things of its Android shell (GoldenEyeActivity): the pause
// menu being up, the refresh rates the screen offers, and changing the game
// folder. Everywhere else these do nothing.
//
// Call from the UI thread. A call that cannot be made logs one
// `GESHELL <what> failed: <step>` line and is otherwise harmless.

#pragma once

#include <functional>
#include <string>
#include <vector>

namespace ge::shell {

#if defined(__ANDROID__)

// The other direction: the shell telling the game that the app has left the
// front (Home, another app, the screen turning off) or has come back. The
// shell only says so once the game's own picture is on screen. The handler
// runs on Android's main thread, not on the game's UI thread.
void SetAwayHandler(std::function<void(bool away)> handler);

// Registers the methods the shell calls in the game. Once, at startup, before
// the shell can call them.
void RegisterNatives();

// Tells the shell the pause menu has opened or closed, so the on-screen touch
// controls get out of its way and come back afterwards.
void SetMenuOpen(bool open);

// The refresh rates the screen offers at its current size, in Hz, ascending.
// Empty if they cannot be read.
std::vector<int> RefreshRates();

// The screen's size in real pixels, long side first; {0, 0} if it cannot be
// read. For the moment before the game has a surface of its own to measure.
struct Size {
  int width = 0;
  int height = 0;
};
Size ScreenSize();

// How the picture is turned on the screen, in quarter turns (Android's
// Surface.ROTATION_0 to ROTATION_270); 0 if it cannot be read. Any thread.
int ScreenRotation();

// Closes the game and opens the setup screen to choose the game folder again.
// Does not return when it works: the shell ends the process once the setup
// screen is on its way.
void RequestChangeFolder();

// Closes the game and opens the saved games screen (export and import). Does
// not return when it works, for the same reason.
void RequestSaves();

// Closes the game and opens the online play screen (name, server, on or off).
// Does not return when it works, for the same reason: what is typed there is
// read when the game starts.
void RequestOnline();

// Closes the game's screen, takes it off the recent-apps list and ends the
// process. Does not return when it works.
void RequestQuit();

// The game's rumble, for the shell to make: the two motor speeds (0 to 65535)
// and where the player wants it (ge::rumble::With as a number). Any thread.
void Rumble(int left, int right, int with);

// False while the shell's loading or error screen still covers the game, so
// nothing drawn by the game (the pause menu) could be seen. True if the shell
// cannot be asked.
bool GameOnScreen();

// How hot Android says the device is (PowerManager.THERMAL_STATUS_*: 0 none,
// 1 light, 2 moderate, 3 severe, up to 6), or -1 where it cannot say. Any
// thread.
int HeatStatus();

// The battery, as one number: its charge in percent, plus 1000 while it is
// charging; -1 where the device cannot say. ge::menu::BatteryFor reads it.
int BatteryStatus();

// Whether the owner has the device showing times as 21:05 and not 9:05 PM.
bool Clock24();

// Moves a picture the game has written into the device's Pictures (the album
// "GoldenEye 007"), where the gallery shows it. False if it stays where it is.
// Any thread.
bool PublishScreenshot(const std::string& path);

// Packs the logs (without the player's online name or server) and opens
// Android's share sheet. False if there was nothing to pack. UI thread.
bool ShareLogs();

#else

inline void SetAwayHandler(std::function<void(bool)>) {}
inline void RegisterNatives() {}
inline void SetMenuOpen(bool) {}
inline void RequestQuit() {}
inline void Rumble(int, int, int) {}
inline bool GameOnScreen() { return true; }
inline int HeatStatus() { return -1; }
inline int BatteryStatus() { return -1; }
inline bool Clock24() { return true; }
inline bool PublishScreenshot(const std::string&) { return false; }
inline bool ShareLogs() { return false; }
inline std::vector<int> RefreshRates() { return {}; }
struct Size {
  int width = 0;
  int height = 0;
};
inline Size ScreenSize() { return {}; }
inline int ScreenRotation() { return 0; }
inline void RequestChangeFolder() {}
inline void RequestSaves() {}
inline void RequestOnline() {}

#endif

}  // namespace ge::shell
