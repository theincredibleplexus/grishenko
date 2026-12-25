// ge - ReXGlue Recompiled Project
//
// What the online play screen saved, as the game reads it when it starts.
//
// On Android the game's own menu has no keyboard, so the name other players
// see and the server's address are typed on a screen of the app
// (OnlineActivity), which keeps them in a small file beside the settings:
// "ge_online.txt" in the user folder, one "setting=value" to a line under the
// game's own setting names. This is the reading half. It takes the three
// settings that screen owns and nothing else, and only values the screen
// itself would save: the file is for one purpose, and a line for any other
// setting in it is not this file's to change.
//
// Nothing here touches the engine or the disk: the caller reads the file and
// applies what comes back (GeApp::ApplyOnlineFile).

#pragma once

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace ge::onlinefile {

// Inside the user folder. The same name as OnlineSettings.FILE on the Java side.
inline constexpr const char* kFileName = "ge_online.txt";

// As long as a name can be on the console, and as the game's server setting holds.
inline constexpr size_t kMaxName = 15;
inline constexpr size_t kMaxServer = 63;

struct Setting {
  std::string name;
  std::string value;
  bool operator==(const Setting&) const = default;
};

namespace detail {

inline bool IsLetterOrDigit(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

inline std::string_view Trim(std::string_view s) {
  const char* ws = " \t\r\n";
  const size_t b = s.find_first_not_of(ws);
  if (b == std::string_view::npos) return {};
  return s.substr(b, s.find_last_not_of(ws) - b + 1);
}

// "true" or "false" whatever the capitals; empty for anything else.
inline std::string OnOrOff(std::string_view value) {
  std::string lower(value);
  for (char& c : lower) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return lower == "true" || lower == "false" ? lower : std::string();
}

inline bool IsName(std::string_view value) {
  if (value.empty() || value.size() > kMaxName) return false;
  for (char c : value) {
    if (!IsLetterOrDigit(c) && c != ' ') return false;
  }
  return true;
}

inline bool IsServer(std::string_view value) {
  if (value.empty() || value.size() > kMaxServer) return false;
  for (char c : value) {
    if (!IsLetterOrDigit(c) && c != '.' && c != '-' && c != ':' && c != '_') return false;
  }
  return true;
}

}  // namespace detail

// The settings the file gives, in a fixed order: on or off, the name, the
// server. One that is absent, or whose value the screen would not have saved,
// is left out, and the game keeps its own. '#' starts a comment.
inline std::vector<Setting> Parse(std::string_view text) {
  static constexpr std::array<const char*, 3> kNames = {"ge_online_enable", "ge_username",
                                                        "ge_online_server"};
  std::array<std::string, 3> values;
  std::array<bool, 3> have = {false, false, false};

  size_t start = 0;
  while (start <= text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string_view::npos) end = text.size();
    std::string_view line = text.substr(start, end - start);
    start = end + 1;

    const size_t hash = line.find('#');
    if (hash != std::string_view::npos) line = line.substr(0, hash);
    const size_t eq = line.find('=');
    if (eq == std::string_view::npos) continue;
    const std::string_view name = detail::Trim(line.substr(0, eq));
    const std::string_view value = detail::Trim(line.substr(eq + 1));

    if (name == kNames[0]) {
      const std::string on = detail::OnOrOff(value);
      if (!on.empty()) {
        values[0] = on;
        have[0] = true;
      }
    } else if (name == kNames[1]) {
      if (detail::IsName(value)) {
        values[1] = std::string(value);
        have[1] = true;
      }
    } else if (name == kNames[2]) {
      if (detail::IsServer(value)) {
        values[2] = std::string(value);
        have[2] = true;
      }
    }
  }

  std::vector<Setting> out;
  for (size_t i = 0; i < kNames.size(); ++i) {
    if (have[i]) out.push_back(Setting{kNames[i], values[i]});
  }
  return out;
}

}  // namespace ge::onlinefile
