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

namespace {

bool Read(std::tm* parts) {
  const std::time_t now = std::time(nullptr);
#ifdef _WIN32
  return localtime_s(parts, &now) == 0;
#else
  return localtime_r(&now, parts) != nullptr;
#endif
}

}  // namespace

Time Local() {
  std::tm parts{};
  if (!Read(&parts)) {
    return {};
  }
  return {parts.tm_hour, parts.tm_min};
}

Moment LocalMoment() {
  std::tm parts{};
  if (!Read(&parts)) {
    return {};
  }
  return {parts.tm_year + 1900, parts.tm_mon + 1, parts.tm_mday,
          parts.tm_hour,        parts.tm_min,     parts.tm_sec};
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
