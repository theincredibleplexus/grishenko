// ge - ReXGlue Recompiled Project
//
// The time of day where the player is. See ge_clock.h.

#include "ge_clock.h"

#include <ctime>

#include "ge_android_shell.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace ge::clock {

Time Local() {
  const std::time_t now = std::time(nullptr);
  std::tm parts{};
#ifdef _WIN32
  if (localtime_s(&parts, &now) != 0) {
    return {};
  }
#else
  if (localtime_r(&now, &parts) == nullptr) {
    return {};
  }
#endif
  return {parts.tm_hour, parts.tm_min};
}

bool TwentyFourHour() {
#if defined(__ANDROID__)
  return ge::shell::Clock24();
#elif defined(_WIN32)
  // "0" is AM / PM, "1" is 24 hour.
  wchar_t kind[4] = {};
  if (GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_ITIME, kind, 4) > 0) {
    return kind[0] != L'0';
  }
  return true;
#else
  return true;
#endif
}

}  // namespace ge::clock
